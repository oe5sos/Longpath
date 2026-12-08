#!/usr/bin/env node
// Pruefstand fuer die Notebook-Fassung (body.nb) -- Runde 24, 2026-12-03.
//
// Faehrt die ECHTE Seite in einem kopflosen Chrome (eigenes Wegwerf-Profil,
// offscreen, nie das Profil des Betreibers) gegen die Attrappe (attrappe.py,
// --still: kein Senden moeglich). Gesteuert ueber das DevTools-Protokoll,
// ohne Zusatzpakete: Node bringt WebSocket und fetch mit.
//
// Geprueft wird die Bedienung, nicht nur ob ein Knoten da ist:
//   - Aufbau ohne einen einzigen Laufzeitfehler (am 03.12. brach der ganze
//     Aufbau ab, weil eine Zeile $('agc') vor dem Einhaengen las -- die
//     Seite stand dann ohne Combined, Pillen und Panadapter da);
//   - 1024 Punkte am Notebook, 373 am Handy, und zurueck (Umschalten);
//   - Trennbalken ziehen, Grenzen 20/85 %, gemerkt;
//   - ⤢ auf einem Panel, 🔒 sperrt ⤢;
//   - Combined-Reiter TX · Rotor / Log · Mem · RX;
//   - ⚙ Panadapter (Menue, Untermenue, All display settings…), ⚙ S-Meter/SWR (Menue), ✕ und „+";
//   - Kopfregler (Lautstaerke) folgt dem Zeiger;
//   - Leistung bei 1024 Punkten: Bildtakt und Rechenzeit je Bild.
//
//     node pruefe-notebook.mjs
//
// Braucht Google Chrome unter /Applications (oder CHROME=Pfad). Fehlt er,
// meldet der Pruefstand das und endet mit 2 -- kein falsches Gruen.

import { spawn } from 'node:child_process';
import { mkdtempSync, rmSync, existsSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';
import { createServer } from 'node:net';

const hier = dirname(fileURLToPath(import.meta.url));
const CHROME = process.env.CHROME ||
  '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
let fehler = 0;
const pruefe = (name, ok, text = '') => {
  if (ok) { console.log(`  ok    ${name}`); }
  else { console.log(`  FEHLT ${name}${text ? ': ' + text : ''}`); fehler++; }
};
const warte = (ms) => new Promise((r) => setTimeout(r, ms));
const freierPort = () => new Promise((ok) => {
  const s = createServer(); s.listen(0, '127.0.0.1', () => { const p = s.address().port; s.close(() => ok(p)); });
});

if (!existsSync(CHROME)) {
  console.log(`Chrome fehlt (${CHROME}) — Pruefstand nicht gefahren.`);
  process.exit(2);
}

const kinder = [];
const profil = mkdtempSync(join(tmpdir(), 'pruefe-nb-'));
const aufraeumen = () => {
  for (const k of kinder) { try { k.kill('SIGKILL'); } catch (e) { /* schon weg */ } }
  try { rmSync(profil, { recursive: true, force: true }); } catch (e) { /* egal */ }
};
process.on('exit', aufraeumen);
process.on('SIGINT', () => { aufraeumen(); process.exit(130); });

const starte = (cmd, args, bereit) => new Promise((ok, nein) => {
  const p = spawn(cmd, args, { stdio: ['ignore', 'pipe', 'pipe'] });
  kinder.push(p);
  let aus = '';
  const sieh = (d) => { aus += d.toString(); const m = bereit(aus); if (m) { ok({ p, m }); } };
  p.stdout.on('data', sieh); p.stderr.on('data', sieh);
  p.on('error', nein);
  setTimeout(() => nein(new Error(`${cmd} kam nicht hoch:\n${aus.slice(-400)}`)), 15000);
});

// ── Aufbau: Attrappe, Webserver, Chrome ────────────────────────────────────
const attPort = await freierPort(), webPort = await freierPort();
await starte('python3', ['-I', '-u', join(hier, 'attrappe.py'), '--port', String(attPort), '--still'],
  (a) => /lausch|listen|:\d+/i.test(a));
await starte('python3', ['-I', '-u', '-m', 'http.server', String(webPort), '--bind', '127.0.0.1', '--directory', hier],
  (a) => /Serving|HTTP/i.test(a));
const { m: devtools } = await starte(CHROME, ['--headless=new', '--remote-debugging-port=0',
  `--user-data-dir=${profil}`, '--no-first-run', '--no-default-browser-check',
  '--window-size=1440,900', '--force-device-scale-factor=2', '--mute-audio', 'about:blank'],
  (a) => (a.match(/DevTools listening on (ws:\/\/\S+)/) || [])[1]);
const cdpPort = new URL(devtools).port;
const ziele = await (await fetch(`http://127.0.0.1:${cdpPort}/json/list`)).json();
const seite = ziele.find((z) => z.type === 'page');
const ws = new WebSocket(seite.webSocketDebuggerUrl);
await new Promise((ok) => { ws.onopen = ok; });
let nr = 0;
const offen = new Map();
const laufzeitFehler = [];
ws.onmessage = (e) => {
  const m = JSON.parse(e.data);
  if (m.id && offen.has(m.id)) { offen.get(m.id)(m); offen.delete(m.id); return; }
  if (m.method === 'Runtime.exceptionThrown') {
    const d = m.params.exceptionDetails;
    laufzeitFehler.push((d.exception && d.exception.description || d.text || '').split('\n').slice(0, 2).join(' | '));
  }
  if (m.method === 'Runtime.consoleAPICalled' && m.params.type === 'error') {
    laufzeitFehler.push('console.error: ' + m.params.args.map((a) => a.value ?? a.description ?? '').join(' ').slice(0, 160));
  }
};
const cdp = (method, params = {}) => new Promise((ok) => {
  const id = ++nr; offen.set(id, ok); ws.send(JSON.stringify({ id, method, params }));
});
const js = async (ausdruck) => {
  const r = await cdp('Runtime.evaluate', { expression: `(async () => { ${ausdruck} })()`, awaitPromise: true, returnByValue: true });
  if (r.result && r.result.exceptionDetails) {
    throw new Error(r.result.exceptionDetails.exception?.description || r.result.exceptionDetails.text);
  }
  return r.result && r.result.result ? r.result.result.value : undefined;
};
const groesse = (width, height, mobile = false) =>
  cdp('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: 2, mobile });
const laden = async () => { await cdp('Page.reload', { ignoreCache: true }); await warte(3500); };

await cdp('Runtime.enable');
await cdp('Page.enable');
await groesse(1440, 900);
await cdp('Page.navigate', { url: `http://127.0.0.1:${webPort}/` });
await warte(1500);
// Sauberer Ausgangszustand: nur die Adresse der Attrappe, nichts Gemerktes.
await js(`Object.keys(localStorage).filter(k => k.startsWith('handfunke.')).forEach(k => localStorage.removeItem(k));
  localStorage.setItem('handfunke.adresse', '127.0.0.1:${attPort}'); return 1;`);
await laden();

// ── 1. Aufbau ──────────────────────────────────────────────────────────────
console.log('Aufbau am Notebook (1440 × 900)\n');
{
  const z = await js(`return { nb: document.body.classList.contains('nb'), modes: !!document.getElementById('modes'),
    comb: !!document.querySelector('#dtRechts .dtPnl'), pan: !!document.getElementById('dtMitte'),
    bereit: !!(window.__link && window.__link.ready), punkte: window.__link && window.__link.st.spektrumPunkte };`);
  pruefe('Notebook-Fassung aktiv', z.nb);
  pruefe('mit der Attrappe verbunden', z.bereit);
  pruefe('Combined, Panadapter und Pillen stehen', z.comb && z.pan && z.modes);
  pruefe('1024 Punkte angefordert', z.punkte === 1024, `gemeldet ${z.punkte}`);
  pruefe('kein Laufzeitfehler beim Aufbau', laufzeitFehler.length === 0, laufzeitFehler.slice(0, 3).join(' // '));
}

// ── 2. Trennbalken ─────────────────────────────────────────────────────────
console.log('\nTrennbalken Panadapter / Wasserfall\n');
{
  const zieh = (d) => js(`const pan = document.getElementById('pan'); const r = pan.getBoundingClientRect();
    const x = r.left + 200, y = r.bottom - 32 + 2;
    const ev = (t, yy) => new PointerEvent(t, { bubbles: true, clientX: x, clientY: yy, pointerId: 7, isPrimary: true, button: 0, buttons: 1 });
    pan.dispatchEvent(ev('pointerdown', y)); pan.dispatchEvent(ev('pointermove', y + (${d}))); pan.dispatchEvent(ev('pointerup', y + (${d})));
    await new Promise(r => setTimeout(r, 300));
    return { h: Math.round(pan.getBoundingClientRect().height), c: pan.height, ls: localStorage.getItem('handfunke.panAnteil') };`);
  const vorher = await js(`return Math.round(document.getElementById('pan').getBoundingClientRect().height);`);
  const runter = await zieh(100);
  pruefe('nach unten ziehen vergroessert den Panadapter', runter.h > vorher + 50, `${vorher} -> ${runter.h}`);
  pruefe('Zeichenflaeche folgt (Geraetepixel = 2 × CSS)', runter.c === runter.h * 2, `${runter.c} gegen ${runter.h}`);
  const oben = await zieh(-3000);
  pruefe('untere Grenze 20 %', oben.ls === '20', oben.ls);
  const unten = await zieh(3000);
  pruefe('obere Grenze 85 %', unten.ls === '85', unten.ls);
  await zieh(-3000); await zieh(0);
  await js(`localStorage.setItem('handfunke.panAnteil', '40'); return 1;`);
  await laden();
  const n = await js(`const pan = document.getElementById('pan'); return { flex: pan.style.flex, h: pan.getBoundingClientRect().height, c: pan.height,
    s: pan.closest('.scope').getBoundingClientRect().height };`);
  pruefe('gemerkte Teilung gilt nach dem Neuladen', n.flex.startsWith('0 0 40%'), n.flex);
  pruefe('und die Zeichenflaeche hat die neue Hoehe', Math.abs(n.c - Math.round(n.h) * 2) <= 2, `${n.c} gegen ${n.h}`);
  await js(`localStorage.removeItem('handfunke.panAnteil'); return 1;`);
}

// ── 3. ⤢ und 🔒 ─────────────────────────────────────────────────────────────
console.log('\n⤢ und 🔒\n');
{
  const r = await js(`const p = document.querySelector('#dtLinks .dtSpots'); const z = p.querySelector('.dtFkZoom'), s = p.querySelector('.dtFkSchloss');
    const o = {};
    z.click(); o.gross = p.classList.contains('dtGross'); o.zeichen = z.textContent;
    z.click(); o.zurueck = !p.classList.contains('dtGross');
    s.click(); o.schloss = s.textContent; z.click(); o.gesperrt = !p.classList.contains('dtGross');
    s.click(); o.offen = s.textContent; z.click(); o.wieder = p.classList.contains('dtGross'); z.click();
    o.ls = localStorage.getItem('handfunke.schloss'); return o;`);
  pruefe('⤢ macht das Panel gross, Zeichen ⤡', r.gross && r.zeichen === '⤡');
  pruefe('⤡ stellt zurueck', r.zurueck);
  pruefe('🔒 sperrt ⤢', r.schloss === '🔒' && r.gesperrt);
  pruefe('🔓 gibt ⤢ wieder frei', r.offen === '🔓' && r.wieder);
  pruefe('Schloss gemerkt und wieder geloest', r.ls === '[]', r.ls);
}

// ── 4. Combined-Reiter ─────────────────────────────────────────────────────
console.log('\nCombined-Reiter\n');
{
  const r = await js(`const c = document.querySelector('#dtRechts .dtPnl'); const o = {};
    const sicht = (sel) => { const e = c.querySelector(sel); return !!e && e.getBoundingClientRect().height > 0; };
    for (const [k, sel] of [['tx', '#dtTx'], ['rl', '#dtRotorLog'], ['mem', '#dtSpeicher'], ['rx', '.dtModeWahl']]) {
      c.querySelector('.dtReiter[data-reiter="' + k + '"]').click();
      await new Promise(r => setTimeout(r, 80));
      o[k] = sicht(sel) && c.querySelector('.dtReiter[data-reiter="' + k + '"]').classList.contains('an');
    }
    o.rxOhneTx = !sicht('#dtTx');
    const kopf = c.querySelector('.dtKopf'); o.ueber = kopf.scrollWidth - kopf.clientWidth;
    return o;`);
  pruefe('TX zeigt PWR/Mikrofon', r.tx);
  pruefe('Rotor / Log', r.rl);
  pruefe('Mem', r.mem);
  pruefe('RX zurueck, TX wieder weg', r.rx && r.rxOhneTx);
  pruefe('Kopf ohne Ueberlauf', r.ueber <= 0, `${r.ueber} px`);
}

// ── 4b. Rotor / Log wie RotorLogbookPanel (Runde 34) ────────────────────────
// Peilen nach dem Tippen, Enter traegt NICHT ein, „Log QSO" traegt ein (gegen
// die Attrappe), die Kopfzeile A/Schloss/Antenne nur bei RX.
console.log('\nRotor / Log\n');
{
  const r = await js(`const c = document.querySelector('#dtRechts .dtPnl'); const o = {};
    c.querySelector('.dtReiter[data-reiter="rl"]').click();
    await new Promise(z => setTimeout(z, 100));
    o.kopfWeg = c.querySelector('.dtSliceZeile').getBoundingClientRect().height === 0;
    o.rotorStatus = document.getElementById('qsoMeldung').textContent;
    const f = document.getElementById('qsoRuf'); o.feldDa = !!f.closest('#dtRotorLog');
    f.value = 'JN78'; f.dispatchEvent(new Event('input', { bubbles: true }));
    await new Promise(z => setTimeout(z, 1600));
    o.gitter = [...document.querySelectorAll('.dtRlGitter b')].map(b => b.textContent).join('|');
    f.value = 'JA1QRS'; f.dispatchEvent(new Event('input', { bubbles: true }));
    await new Promise(z => setTimeout(z, 1200));
    const wz = document.getElementById('qsoDupe');
    o.worked = wz.textContent + '|' + getComputedStyle(wz).color;
    o.flagge = document.querySelector('.dtRlStation').textContent;
    f.value = 'JN78'; f.dispatchEvent(new Event('input', { bubbles: true }));
    await new Promise(z => setTimeout(z, 1600));
    o.an = !document.querySelector('.dtRotorKnoepfe').hidden;
    o.lp = document.querySelector('.dtRlLp').textContent + '/' + document.querySelector('.dtRlLp').disabled;
    o.rot = document.querySelector('.dtRlRotate').textContent + '/' + document.querySelector('.dtRlRotate').disabled;
    o.marke = [...document.querySelectorAll('#rotorKlein path')].some(x => x.getAttribute('visibility') !== 'hidden' && x.getAttribute('fill') === '#4a7ba8');
    f.value = 'DL9PRF'; f.dispatchEvent(new Event('input', { bubbles: true }));
    const meldVor = document.getElementById('qsoMeldung').textContent;   // Rotor-Statuszeile (R154)
    f.dispatchEvent(new KeyboardEvent('keydown', { key: 'Enter', bubbles: true, cancelable: true }));
    await new Promise(z => setTimeout(z, 900));
    o.enterOhneLog = document.getElementById('qsoMeldung').textContent === meldVor && !/Logged|eingetragen/.test(meldVor);
    o.vorher = document.querySelector('.dtRlStation').textContent;
    document.querySelector('.dtRlLogQso').click();
    await new Promise(z => setTimeout(z, 2500));
    o.meld = document.getElementById('qsoMeldung').textContent;
    o.tabelle = (document.querySelector('.dtLogTab:not(.dtSpotTab) tbody td.c') || {}).textContent;
    o.leer = [...document.querySelectorAll('.dtRlGitter b')].map(b => b.textContent).join('|') + '#' + document.querySelector('.dtRlStation').textContent;
    o.zeilen = document.querySelectorAll('.dtLogTab:not(.dtSpotTab) tbody tr').length;
    f.value = 'DL9PRF'; f.dispatchEvent(new Event('input', { bubbles: true }));
    await new Promise(z => setTimeout(z, 1200));
    const echt = window.confirm; let frage = '';
    window.confirm = (t) => { frage = t; return false; };
    document.querySelector('.dtRlLogQso').click();
    await new Promise(z => setTimeout(z, 300));
    window.confirm = echt;
    o.dupe = frage + '|' + document.getElementById('qsoMeldung').textContent;
    // Gegenstueck: OE1AAA steht auf 20m CW, aber vom 02.10. -- kein Doppel.
    f.value = 'OE1AAA'; f.dispatchEvent(new Event('input', { bubbles: true }));
    await new Promise(z => setTimeout(z, 1200));
    let frage2 = null; window.confirm = (t) => { frage2 = t; return false; };
    document.querySelector('.dtRlLogQso').click();
    await new Promise(z => setTimeout(z, 1500));
    window.confirm = echt;
    o.alt = String(frage2) + '|' + document.getElementById('qsoMeldung').textContent;
    document.querySelector('.dtRlZahn').click();
    o.rlMenue = [...document.querySelectorAll('.dtQMenue > div')].map(x => x.textContent).join('|');
    o.rlGrau = document.querySelectorAll('.dtQMenue .dtQEintrag.aus').length;
    document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape' }));
    o.rlZu = !document.querySelector('.dtQMenue');
    // Runde 151: Rechtsklick auf die Rose wie buildAimMenu.
    const rose = document.querySelector('#dtRotorLog #kompassBox');
    const rb = rose.getBoundingClientRect();
    rose.dispatchEvent(new MouseEvent('contextmenu', { bubbles: true, cancelable: true, clientX: rb.x + 20, clientY: rb.y + 20 }));
    await new Promise(z => setTimeout(z, 500));
    const hm = document.querySelector('.dtQMenue[data-ebene="0"]');
    o.roseMenue = hm ? [...hm.children].map(x => x.textContent || '-').join('|') : 'fehlt';
    o.roseLage = hm ? Math.abs(hm.getBoundingClientRect().x - (rb.x + 20)) < 2 : false;
    const ja = hm && [...hm.querySelectorAll('.dtQEintrag')].find(x => x.textContent.startsWith('JA kurz'));
    if (ja) { ja.dispatchEvent(new Event('pointerenter')); }
    const um = document.querySelector('.dtQMenue[data-ebene="1"]');
    const hin = um && [...um.querySelectorAll('.dtQEintrag')].find(x => x.textContent === 'Hierhin zielen');
    if (hin) { hin.click(); }
    await new Promise(z => setTimeout(z, 500));
    o.roseZiel = document.querySelector('.dtRlRotate').textContent + '/' + !document.querySelector('.dtQMenue');
    c.querySelector('.dtReiter[data-reiter="rx"]').click();
    await new Promise(z => setTimeout(z, 100));
    o.kopfRx = c.querySelector('.dtSliceZeile').getBoundingClientRect().height > 0;
    return o;`);
  pruefe('Kopfzeile nicht auf Rotor / Log', r.kopfWeg);
  pruefe('Statuszeile wie am Mac: "Rotator connected — …" (rotor_ist Feld 4)', r.rotorStatus === 'Rotator connected — rotctld 127.0.0.1:4533', JSON.stringify(r.rotorStatus));
  pruefe('Rufzeichenfeld im Panel', r.feldDa);
  pruefe('SHORT/LONG/DIST/LOC nach dem Tippen', r.gitter === '53°|233°|111 km|JN78', r.gitter);
  pruefe('Enter traegt nicht ein', r.enterOhneLog);
  pruefe('„Log QSO" traegt ein', /^Logged DL9PRF on 20m$/.test(r.meld || ''), r.meld);
  pruefe('neuer Kontakt oben in der Tabelle', r.tabelle === 'DL9PRF', r.tabelle);
  pruefe('Flagge vor der Stationszeile wie setStationLine', /^\u{1F1EF}\u{1F1F5} Japan · \d+ km \(from prefix\)$/u.test(r.flagge || ''), r.flagge);
  pruefe('worked-Zeile von Longpath: NEW DXCC gruen (log_worked)', r.worked === 'NEW DXCC|rgb(111, 163, 132)', r.worked);
  pruefe('Rotate/LP wie aktualisiereDrehknoepfe (LP 233°, 53° — blocked, Ziel auf der Rose)', r.an && r.lp === 'LP 233°/false' && r.rot === '53° — blocked/true' && r.marke, r.an + ' ' + r.lp + ' ' + r.rot + ' ' + r.marke);
  pruefe('nach dem Loggen: Raster und Stationszeile leer', /Germany/.test(r.vorher) && r.leer === '—|—|—|—#', r.vorher + ' -> ' + r.leer);
  pruefe('Tabelle bis 12 Zeilen (log_last:12)', r.zeilen > 0 && r.zeilen <= 12, r.zeilen);
  pruefe('alter Kontakt auf Band+Mode: keine Rueckfrage (2-Minuten-Regel)', r.alt === 'null|Logged OE1AAA on 20m', JSON.stringify(r.alt));
  pruefe('Doppel-QSO: Rueckfrage wie logContact, Nein traegt nicht ein', r.dupe === 'You already have DL9PRF on 20m at about this time.\n\nLog it again?|Not logged — DL9PRF is already in the log', JSON.stringify(r.dupe));
  pruefe('Rechtsklick auf die Rose: Menue wie buildAimMenu am Zeiger', r.roseMenue === 'Peilen▸|-|JA kurz · 40°▸|Ziel 2 (leer)▸|Pfeil · 270°▸|Ziel 4 (leer)▸|-|Park · 180°▸|Gegenkurs (±180°)|-|Rotor-Einstellungen…' && r.roseLage, r.roseMenue + ' ' + r.roseLage);
  pruefe('„Hierhin zielen" setzt das Ziel fuer Rotate', r.roseZiel === 'Rotate 40°/true', r.roseZiel);
  pruefe('Kopfzeile bei RX wieder da', r.kopfRx);
  pruefe('⚙ im Rufzeichenkopf: Menue wie zeigeOptionen, nur „Show the rose" ohne Grau', r.rlMenue.startsWith('Rotor / Log|✓Show the rose|') && r.rlMenue.endsWith('Open logbook…') && r.rlGrau === 6 && r.rlZu, r.rlMenue + ' ' + r.rlGrau);
}

// ── 4c. Schrift und Farbe wie am Mac gemessen (Runde 90, 06.12.) ──────────
// Menlo (monoFont), kAppBg, Skala kTextScale in 9 px, Rille kButtonBg,
// TX-Reiter ohne Doppelrand, Panadapter-Kopf in der Systemschrift.
console.log('\nSchrift und Farbe wie Longpath\n');
{
  const r = await js(`const o = {};
    o.mono = getComputedStyle(document.documentElement).getPropertyValue('--mono').trim();
    o.grund = getComputedStyle(document.body).backgroundColor;
    const s = document.getElementById('gaugeSvg'), t = s.querySelector('.tlV text');
    const vb = s.viewBox.baseVal, b = s.getBoundingClientRect();
    o.tlPx = parseFloat(getComputedStyle(t).fontSize) * Math.min(b.width / vb.width, b.height / vb.height);
    o.tlFarbe = getComputedStyle(t).fill; o.tlFam = getComputedStyle(t).fontFamily;
    o.rille = [...s.querySelectorAll('path')].map(p => p.getAttribute('stroke')).includes('#1a1a1e');
    o.pan = getComputedStyle(document.querySelector('#dtPanKopf .caps')).fontFamily;
    const c = document.querySelector('#dtRechts .dtPnl');
    c.querySelector('.dtReiter[data-reiter="tx"]').click();
    await new Promise(z => setTimeout(z, 100));
    o.txRand = [...c.querySelectorAll('.caps')].find(x => x.textContent === 'FWD').getBoundingClientRect().x - c.getBoundingClientRect().x;
    const l = [...c.querySelectorAll('*')].find(x => x.children.length === 0 && x.textContent === 'Power');
    o.leistung = getComputedStyle(l).fontWeight;
    c.querySelector('.dtReiter[data-reiter="rx"]').click();
    await new Promise(z => setTimeout(z, 100));
    o.rxRand = c.querySelector('.dtSliceZeile').getBoundingClientRect().x - c.getBoundingClientRect().x;
    o.koepfe = ['.meter .kopf', '#ft8Kopf', '.dtBwPnl .dtKopf', '#dtCombined > .dtKopf', '.dtSpots .dtLogKopf'].map(q => {
      const k = document.querySelector(q), t = k.querySelector('.caps') || k.querySelector('span');
      return [Math.round(k.getBoundingClientRect().height), getComputedStyle(k).backgroundColor, getComputedStyle(t).fontSize, getComputedStyle(t).color].join(' '); });
    o.platte = getComputedStyle(document.querySelector('#instrumente .meter')).backgroundImage;
    return o;`);
  pruefe('Mono ist Menlo (monoFont), nicht SF Mono', r.mono.startsWith('Menlo'), r.mono);
  pruefe('Fenstergrund kAppBg #08080a', r.grund === 'rgb(8, 8, 10)', r.grund);
  pruefe('Skalenzahlen 9 px Menlo in #7e7e85', Math.abs(r.tlPx - 9) < 0.3 && r.tlFarbe === 'rgb(126, 126, 133)' && r.tlFam.startsWith('Menlo'), r.tlPx.toFixed(2) + ' ' + r.tlFarbe);
  pruefe('Rille in kButtonBg', r.rille);
  pruefe('Panadapter-Kopf in der Systemschrift', !/Menlo|mono/i.test(r.pan.split(',')[0]), r.pan);
  pruefe('TX-Reiter: Rand 6 px wie TxApplet', r.txRand <= 8, String(r.txRand));
  pruefe('Leistung/Tune in normaler Staerke', r.leistung === '400', r.leistung);
  pruefe('RX-Reiter: Rand 4 px wie RxApplet', r.rxRand <= 6, String(r.rxRand));
  pruefe('alle Koepfe 22 px, #17171b, Titel 9 px kLabelMid', r.koepfe.every(k => k === '22 rgb(23, 23, 27) 9px rgb(130, 130, 136)'), r.koepfe.join(' / '));
  pruefe('Instrumente auf der Platte #17171b -> #0e0e10, Griff bleibt', /rgb\(23, 23, 27\).*rgb\(14, 14, 16\)/.test(r.platte) && /M9.5 13.5/.test(r.platte), r.platte.slice(-80));
}

// ── 4d. Fussleiste wie am Mac gemessen (Runde 92, 06.12.) ─────────────────
console.log('\nFussleiste: Kasten mittig, SystemTile zweizeilig\n');
{
  const r = await js(`const q = (s) => document.querySelector(s), b = (s) => q(s).getBoundingClientRect();
    const links = b('footer .dtZustaende').right, st = b('#dtStation'), rechts = b('footer .dtTci').left;
    const sicht = ['fussStatus', 'fussBild', 'fussTon'].filter((i) => { const e = document.getElementById(i); return e && e.getBoundingClientRect().width > 0; });
    return { luftL: st.left - links, luftR: rechts - st.right, sicht,
      cpu: !!q('footer .dtSys .dtCpu'), cpuFarbe: getComputedStyle(q('footer .dtSys .dtCpu')).color,
      cpuWert: getComputedStyle(q('footer .dtSys .dtCpu b')).color,
      kachel: Math.round(b('footer .dtCat .dtKachel').width), strichTci: Math.round(b('#dtTciW').left - b('footer .dtCat > .dtTrenn').right),
      hinweis: q('#dtStation').title };`);
  pruefe('Geraetekasten mittig zwischen Schaltern und CAT', Math.abs(r.luftL - r.luftR) <= 5, r.luftL.toFixed(1) + ' / ' + r.luftR.toFixed(1));
  pruefe('keine Zustandszeile der App in der Leiste', r.sicht.length === 0, r.sicht.join(','));
  pruefe('Zustand steht im Hinweis des Kastens', r.hinweis.length > 0);
  pruefe('SystemTile mit CPU-Zeile, #828288 / #dcdce1', r.cpu && r.cpuFarbe === 'rgb(130, 130, 136)' && r.cpuWert === 'rgb(220, 220, 225)', r.cpuFarbe + ' ' + r.cpuWert);
  pruefe('CAT-Kachel 60 px, Strich→TCI 6 px', r.kachel === 60 && r.strichTci === 6, r.kachel + ' ' + r.strichTci);
}

// ── 4e. TX-Reiter wie TxApplet gemessen (Runde 93, 06.12.) ───────────────
console.log('\nTX-Reiter: Lage, Zeilen, Reiter im Kopf\n');
{
  const r = await js(`const k = [...document.querySelectorAll('#dtCombined .dtKopf .dtReiter')].find((e) => e.textContent.trim() === 'TX');
    k.click();
    const c0 = document.getElementById('dtCombined').getBoundingClientRect().top;
    const b = (s) => document.querySelector(s).getBoundingClientRect();
    const reiter = [...document.querySelectorAll('#dtCombined > .dtKopf .dtReiter')];
    const fuell = document.querySelector('#dtTx .sliders .sl .track i');
    return { hg: Math.round(b('#dtTx .dtHg').top - c0), mox: Math.round(b('.dtTxMox').top - c0), tune: Math.round(b('.dtTxTune').top - c0),
      vox: Math.round(b('.dtTxSchalter button').top - c0), zeile: Math.round(b('#dtTx .dtTxBlind').height),
      fuellung: fuell ? getComputedStyle(fuell).display : 'none',
      reiterH: reiter.map((e) => e.getBoundingClientRect().height), aus: getComputedStyle(reiter.find((e) => !e.classList.contains('an'))).color,
      rinne: Math.round(b('.dtHgRinne').left - b('#dtTx .dtHg').left) };`);
  pruefe('Messblock 5 px unter dem Kopf (Mac 27)', Math.abs(r.hg - 28) <= 1, String(r.hg));
  pruefe('MOX/TUNE gleich verteilt (Mac 34/103)', Math.abs(r.mox - 35) <= 1 && Math.abs(r.tune - 104) <= 1, r.mox + '/' + r.tune);
  pruefe('Schalterreihe bei 139 wie am Mac', Math.abs(r.vox - 140) <= 1, String(r.vox));
  pruefe('Reglerzeilen 17 px', r.zeile === 17, String(r.zeile));
  pruefe('keine Fuellung links vom Griff', r.fuellung === 'none', r.fuellung);
  pruefe('Kopfreiter 16 px, aus in #9a999f', r.reiterH.every((h) => h === 16) && r.aus === 'rgb(154, 153, 159)', r.reiterH.join(',') + ' ' + r.aus);
  pruefe('Rinne 4 px hinter der Beschriftung', r.rinne === 66, String(r.rinne));
}

// ── 5. Klapptafeln, ✕ und „+" ───────────────────────────────────────────────
console.log('\n⚙ Panadapter, ⚙ S-Meter, ✕ und „+"\n');
{
  const r = await js(`const o = {};
    // Runde 80: ⚙ ist ein Menue wie buildDisplayMenu am Mac.
    const eintrag = (t) => [...document.querySelectorAll('.dtQEintrag')].find(x => x.querySelector('.dtQText').textContent.startsWith(t));
    document.querySelector('.dtPanOpt').click();
    o.menue = [...document.querySelectorAll('.dtQMenue .dtQText')].map(x => x.textContent);
    o.gesperrt = !!eintrag('Gap finder') && eintrag('Gap finder').classList.contains('aus');
    // Runde 82: Anzeigezeile wie panReadouts (Grund: Frequenz + SWR, S aus)
    const sicht = (id) => getComputedStyle(document.getElementById(id)).display !== 'none';
    o.zeileVor = [sicht('panS'), sicht('panSwr')];
    // SWR steht rechts, auch wenn S aus ist (Runde 84: rutschte neben „MHz")
    o.swrRechts = document.getElementById('panSwr').getBoundingClientRect().left - document.querySelector('#dtMitte .vfo .unit').getBoundingClientRect().right;
    eintrag('S-meter readout').click();
    document.querySelector('.dtPanOpt').click(); eintrag('SWR readout').click();
    o.zeileNach = [sicht('panS'), sicht('panSwr')];
    document.querySelector('.dtPanOpt').click(); o.sHaken = eintrag('S-meter readout').querySelector('.dtQHaken').textContent;
    eintrag('S-units on the scale').click();
    o.sSkala = JSON.parse(localStorage.getItem('handfunke.anzeige') || '{}').sSkala;
    document.querySelector('.dtPanOpt').click();
    // Runde 84: Spectrum scheme setzt die Durchlassfarbe
    eintrag('Spectrum scheme').dispatchEvent(new PointerEvent('pointerenter'));
    eintrag('Teal green').click();
    o.pd = getComputedStyle(document.body).getPropertyValue('--pd-o').trim();
    document.querySelector('.dtPanOpt').click(); eintrag('Spectrum scheme').dispatchEvent(new PointerEvent('pointerenter'));
    eintrag('Standard').click();
    o.pdStd = getComputedStyle(document.body).getPropertyValue('--pd-o').trim();
    // Runde 85: Spots je Quelle -- eigener Dekoder aus, dann alle zeigen
    document.querySelector('.dtPanOpt').click(); eintrag('Spots').dispatchEvent(new PointerEvent('pointerenter'));
    eintrag('Own decoder').click(); await new Promise(r => setTimeout(r, 300));
    o.spotsAus = JSON.parse(localStorage.getItem('handfunke.anzeige') || '{}').spotsAus;
    o.markenAus = window.__spotMarken ? window.__spotMarken().length : -1;
    o.eigeneAus = window.__spotMarken ? window.__spotMarken().filter(m => m.quelle === 'LONGPATH').length : -1;
    document.querySelector('.dtPanOpt').click(); eintrag('Spots').dispatchEvent(new PointerEvent('pointerenter'));
    eintrag('Show all').click(); await new Promise(r => setTimeout(r, 300));
    o.markenAn = window.__spotMarken ? window.__spotMarken().length : -1;
    document.querySelector('.dtPanOpt').click();
    eintrag('Passband magnifier').click(); o.lupe = document.body.classList.contains('lupe');
    o.menueZu = !document.querySelector('.dtQMenue');
    document.querySelector('.dtPanOpt').click();
    eintrag('Waterfall scheme').dispatchEvent(new PointerEvent('pointerenter'));
    o.unter = document.querySelectorAll('.dtQMenue').length;
    eintrag('Night').click();
    o.nacht = JSON.parse(localStorage.getItem('handfunke.anzeige') || '{}').schema;
    document.querySelector('.dtPanOpt').click();
    eintrag('Waterfall speed').dispatchEvent(new PointerEvent('pointerenter'));
    eintrag('Slow').click();
    o.rate = JSON.parse(localStorage.getItem('handfunke.anzeige') || '{}').rate;
    // Runde 83: Trace smoothing / Trace speed
    document.querySelector('.dtPanOpt').click();
    eintrag('Trace smoothing').dispatchEvent(new PointerEvent('pointerenter'));
    o.glattVor = eintrag('Light').querySelector('.dtQHaken').textContent;
    eintrag('Strong').click();
    document.querySelector('.dtPanOpt').click();
    eintrag('Trace speed').dispatchEvent(new PointerEvent('pointerenter'));
    o.tempoVor = eintrag('Very slow').querySelector('.dtQHaken').textContent;
    eintrag('Fast').click();
    const an = JSON.parse(localStorage.getItem('handfunke.anzeige') || '{}');
    o.glatt = an.glatt; o.spurMs = an.spurMs;
    await new Promise(r => setTimeout(r, 300));
    document.querySelector('.dtPanOpt').click();
    eintrag('All display settings').click();
    await new Promise(r => setTimeout(r, 50));
    const t = document.getElementById('dtFlyout'); o.zeilen = t ? t.children.length : 0;
    const sel = t.querySelector('select'); sel.value = 'Clarity Blue'; sel.dispatchEvent(new Event('change'));
    o.schema = JSON.parse(localStorage.getItem('handfunke.anzeige') || '{}').schema;
    document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape' })); o.zu = !document.getElementById('dtFlyout');
    document.querySelector('.meter .dtFkOpt').click();
    o.sMenue = [...document.querySelectorAll('.dtQMenue .dtQText')].map(x => x.textContent);
    eintrag('Source').dispatchEvent(new PointerEvent('pointerenter'));
    const q = [...document.querySelectorAll('.dtQMenue[data-ebene="1"] .dtQEintrag')];
    o.quelle = q.filter(z => z.querySelector('.dtQHaken').textContent === '✓').map(z => z.textContent.slice(1));
    o.quelleGrau = q.filter(z => z.classList.contains('aus')).length;
    eintrag('Peak hold').dispatchEvent(new PointerEvent('pointerenter'));
    eintrag('Hold').dispatchEvent(new PointerEvent('pointerenter'));
    eintrag('lang (8 s)').click();
    o.halten = JSON.parse(localStorage.getItem('handfunke.smeter') || '{}').halten;
    o.sZu = !document.querySelector('.dtQMenue');
    document.querySelector('#swrBox .dtFkOpt').click();
    eintrag('Peak hold').dispatchEvent(new PointerEvent('pointerenter'));
    [...document.querySelectorAll('.dtQEintrag')].find(x => x.querySelector('.dtQText').textContent === 'Show').click();
    o.wZeigen = JSON.parse(localStorage.getItem('handfunke.swrmeter') || '{}').zeigen;
    o.wHalten = JSON.parse(localStorage.getItem('handfunke.smeter') || '{}').halten;
    document.querySelector('#swrBox .dtFkOpt').click();
    eintrag('Source').dispatchEvent(new PointerEvent('pointerenter'));
    o.wQuelle = [...document.querySelectorAll('.dtQMenue[data-ebene="1"] .dtQEintrag')]
      .filter(z => z.querySelector('.dtQHaken').textContent === '✓').map(z => z.textContent.slice(1));
    document.body.dispatchEvent(new PointerEvent('pointerdown', { bubbles: true })); o.wZu = !document.querySelector('.dtQMenue');
    o.ohneOpt = ['#ft8Kopf', '#rotorKopf', '.dtSpots .dtLogKopf'].map(q => { const h = document.querySelector(q); return h ? !h.querySelector('.dtFkOpt') && !!h.querySelector('.dtFkZoom') : 'fehlt'; });
    document.querySelector('.dtLogPnl .dtFkOpt').click();
    o.logMenue = [...document.querySelectorAll('.dtQMenue .dtQKopf')].map(x => x.textContent).join('|');
    o.logGrau = document.querySelectorAll('.dtQMenue .dtQEintrag.aus').length;
    document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape' }));
    const ft8 = document.getElementById('ft8Feld'); ft8.querySelector('.dtFkZu').click();
    o.ft8Weg = ft8.getBoundingClientRect().height === 0;
    document.querySelector('.dtPlus').click();
    const e = [...document.querySelectorAll('.dtPlusEintrag')]; o.liste = e.map(x => x.textContent);
    e[0].click(); o.ft8Da = ft8.getBoundingClientRect().height > 0;
    o.zuLs = localStorage.getItem('handfunke.zu'); return o;`);
  pruefe('⚙ Panadapter: Menue wie am Mac', r.menue[0] === 'Frequency readout' && r.menue.includes('Waterfall scheme')
    && r.menue[r.menue.length - 1] === 'All display settings…', r.menue.join('|'));
  pruefe('was TCI nicht kann, ist gesperrt', r.gesperrt);
  pruefe('Anzeigezeile: Grund S aus, SWR an', !r.zeileVor[0] && r.zeileVor[1], JSON.stringify(r.zeileVor));
  pruefe('SWR steht rechts, nicht neben „MHz"', r.swrRechts > 200, String(Math.round(r.swrRechts)));
  pruefe('S-meter / SWR readout schalten', r.zeileNach[0] && !r.zeileNach[1] && r.sHaken === '✓', JSON.stringify(r.zeileNach) + r.sHaken);
  pruefe('S-units on the scale aus gemerkt', r.sSkala === false, String(r.sSkala));
  pruefe('Spots: eigener Dekoder aus blendet die Marken aus, Show all holt sie', JSON.stringify(r.spotsAus) === '["LONGPATH"]' && r.eigeneAus === 0 && r.markenAus > 0 && r.markenAn > r.markenAus, JSON.stringify(r.spotsAus) + ' ' + r.markenAus + '/' + r.markenAn);
  pruefe('Spectrum scheme Teal green faerbt den Durchlass, Standard nimmt es zurueck', r.pd === 'rgba(47,165,138,0.360)' && r.pdStd === '', r.pd + ' / ' + r.pdStd);
  pruefe('Passband magnifier schaltet MAG und schliesst', r.lupe && r.menueZu);
  pruefe('Untermenue oeffnet neben dem Eintrag', r.unter === 2, String(r.unter));
  pruefe('Waterfall scheme Night gemerkt', r.nacht === 'Night', r.nacht);
  pruefe('Waterfall speed Slow = jede 2. Zeile', r.rate === 2, String(r.rate));
  pruefe('Trace smoothing: Grund Light, Strong gemerkt', r.glattVor === '✓' && r.glatt === 3, r.glattVor + r.glatt);
  pruefe('Trace speed: Grund 2500 ms, Fast = 150 ms', r.tempoVor === '✓' && r.spurMs === 150, r.tempoVor + r.spurMs);
  pruefe('All display settings… oeffnet die Tafel (7 Zeilen)', r.zeilen === 7, String(r.zeilen));
  pruefe('Scheme gemerkt', r.schema === 'Clarity Blue', r.schema);
  pruefe('Esc schliesst', r.zu);
  pruefe('⚙ S-Meter: Menue wie InstrumentApplet', r.sMenue.join('|') === 'Source|Second reading|Shape|Peak hold|Show frequency', r.sMenue.join('|'));
  pruefe('Source: RX: Signal Avg (rx_sensors), 6 grau', r.quelle.join() === 'RX: Signal Avg' && r.quelleGrau === 6, r.quelle + ' ' + r.quelleGrau);
  pruefe('Peak hold › Hold › lang (8 s) gemerkt und schliesst', r.halten === 8000 && r.sZu, String(r.halten));
  pruefe('⚙ SWR: eigenes Peak hold (Show aus), S-Meter unberuehrt', r.wZeigen === false && r.wHalten === 8000, r.wZeigen + ' ' + r.wHalten);
  pruefe('SWR-Source: TX: SWR', r.wQuelle.join() === 'TX: SWR', r.wQuelle.join());
  pruefe('Klick daneben schliesst', r.wZu);
  pruefe('FT8, Rotor, Spots ohne ⚙ (keine Optionen am Mac), ⤢ bleibt', r.ohneOpt.every(x => x === true), JSON.stringify(r.ohneOpt));
  pruefe('⚙ Log: File/Online/Window, 8 Eintraege grau', r.logMenue === 'File|Online|Window' && r.logGrau === 8, r.logMenue + ' ' + r.logGrau);
  pruefe('✕ schliesst FT8', r.ft8Weg);
  pruefe('„+" listet es', r.liste.length === 1 && /FT8/.test(r.liste[0]), r.liste.join(','));
  pruefe('und holt es zurueck', r.ft8Da && r.zuLs === '[]', r.zuLs);
  const nachLaden = await (async () => { await laden(); return js(`return { stops: document.body.classList.contains('nb'),
    schema: JSON.parse(localStorage.getItem('handfunke.anzeige') || '{}').schema };`); })();
  pruefe('Scheme ueberlebt das Neuladen', nachLaden.schema === 'Clarity Blue');
  await js(`localStorage.removeItem('handfunke.anzeige'); localStorage.removeItem('handfunke.smeter'); localStorage.removeItem('handfunke.lupe'); return 1;`);
}

// ── 5b. Leere Spalte faellt weg (Runde 25) ─────────────────────────────────
console.log('\n✕ Combined, Spalten\n');
{
  const r = await js(`const o = {};
    const breit = () => document.getElementById('dtMitte').getBoundingClientRect().width;
    o.vorher = breit();
    const c = document.getElementById('dtCombined'); o.hatX = !!(c && c.querySelector('.dtFkZu'));
    c.querySelector('.dtFkZu').click();
    await new Promise(r => setTimeout(r, 100));
    o.ohne = document.getElementById('dtGitter').classList.contains('ohneRechts');
    o.nachher = breit();
    o.rechtsKante = Math.round(window.innerWidth - document.getElementById('dtMitte').getBoundingClientRect().right);
    return o;`);
  pruefe('Combined hat ein ✕', r.hatX);
  pruefe('✕ Combined: rechte Spalte faellt weg', r.ohne);
  pruefe('Panadapter waechst um die Spalte', r.nachher - r.vorher >= 340, `${Math.round(r.vorher)} -> ${Math.round(r.nachher)}`);
  pruefe('Rand rechts wie links (2 px, kPanelGapPx)', Math.abs(r.rechtsKante - 2) <= 1, `${r.rechtsKante} px`);
  await laden();
  const n = await js(`const o = {};
    o.ohne = document.getElementById('dtGitter').classList.contains('ohneRechts');
    document.querySelector('.dtPlus').click();
    const e = [...document.querySelectorAll('.dtPlusEintrag')]; o.liste = e.map(x => x.textContent);
    e[0].click(); await new Promise(r => setTimeout(r, 100));
    o.zurueck = !document.getElementById('dtGitter').classList.contains('ohneRechts') &&
      document.getElementById('dtCombined').getBoundingClientRect().height > 0;
    o.zuLs = localStorage.getItem('handfunke.zu'); return o;`);
  pruefe('bleibt nach dem Neuladen zu', n.ohne);
  pruefe('„+" listet Combined', n.liste.length === 1 && /Combined/.test(n.liste[0]), n.liste.join(','));
  pruefe('und holt die Spalte zurueck', n.zurueck && n.zuLs === '[]', n.zuLs);
  // Links alle zu: die linke Spalte faellt ebenso weg.
  const l = await js(`const o = {};
    for (const x of [...document.querySelectorAll('#dtLinks .dtFkZu')]) { if (x.offsetParent) { x.click(); } }
    await new Promise(r => setTimeout(r, 100));
    o.ohne = document.getElementById('dtGitter').classList.contains('ohneLinks');
    o.links = Math.round(document.getElementById('dtMitte').getBoundingClientRect().left);
    localStorage.setItem('handfunke.zu', '[]'); return o;`);
  pruefe('alles links zu: linke Spalte faellt weg', l.ohne && Math.abs(l.links - 2) <= 1, `${l.links} px`);
  await laden();
}

// ── 5c. BANDWIDTH FILTER (Runde 81) ───────────────────────────────────────
console.log('\nBandwidth Filter\n');
{
  const r = await js(`const o = {}, w = (ms) => new Promise(r => setTimeout(r, ms));
    const p = document.querySelector('.dtBwPnl');
    o.da = !!p; if (!p) { return o; }
    const pan = document.getElementById('dtPanFenster');
    o.ueberPan = p.getBoundingClientRect().bottom <= pan.getBoundingClientRect().top;
    o.hoehe = Math.round(p.getBoundingClientRect().height);
    o.titel = p.querySelector('.dtKopf .caps').textContent;
    const f = (k) => p.querySelector('.dtBwFeld[data-k="' + k + '"]');
    await w(300);
    o.start = [f('lo').value, f('w').value, f('hi').value];
    // WIDTH eintippen: haelt bei USB die nahe Kante (LOW)
    f('w').focus(); f('w').value = '1800'; f('w').dispatchEvent(new KeyboardEvent('keydown', { key: 'Enter' }));
    await w(400);
    o.breite = [f('lo').value, f('w').value, f('hi').value];
    o.draht = JSON.stringify(window.__link.st.filter[0]);
    // HIGH-Griff ziehen: +40 px nach rechts
    const cv = p.querySelector('canvas'), cr = cv.getBoundingClientRect();
    const sp = 10000, rw = cr.width - 12, x = (hz) => cr.left + 6 + (hz + sp / 2) / sp * rw;
    const y = cr.top + 30 + (cr.height - 50) / 2;
    const ev = (t, xx) => cv.dispatchEvent(new PointerEvent(t, { clientX: xx, clientY: y, bubbles: true, pointerId: 1, button: 0 }));
    ev('pointerdown', x(1900)); ev('pointermove', x(1900) + 40); ev('pointerup', x(1900) + 40);
    await w(700);
    o.gezogen = window.__link.st.filter[0][1];
    o.var1 = p.querySelector('.dtBwVar[data-i="0"]').textContent;
    // VAR 2 per Rechtsklick ablegen, dann wegstellen und zurueckholen
    const v2 = p.querySelector('.dtBwVar[data-i="1"]');
    v2.dispatchEvent(new MouseEvent('contextmenu', { bubbles: true, cancelable: true }));
    o.var2 = v2.textContent;
    p.querySelector('.dtBwMitte').click(); await w(300);
    f('w').focus(); f('w').value = '2700'; f('w').dispatchEvent(new KeyboardEvent('keydown', { key: 'Enter' })); await w(400);
    v2.click(); await w(400);
    o.zurueck = JSON.stringify(window.__link.st.filter[0]);
    // SPAN schaltet AUTO -> 4 kHz -> ... -> AUTO
    const sk = p.querySelector('.dtBwSpanKn'), sp2 = [];
    for (let i = 0; i < 5; i++) { sk.click(); sp2.push(sk.textContent); }
    o.span = sp2.join('|');
    // LSB: LOW bleibt die nahe Kante, ohne Vorzeichen
    [...document.querySelectorAll('#modes .chip')].find(c => c.textContent === 'LSB').click(); await w(600);
    o.lsb = [f('lo').value, f('hi').value, JSON.stringify(window.__link.st.filter[0])];
    [...document.querySelectorAll('#modes .chip')].find(c => c.textContent === 'USB').click(); await w(400);
    // ⚙: Passband scheme (Runde 86)
    p.querySelector('.dtFkOpt').click();
    const qe = (t) => [...document.querySelectorAll('.dtQEintrag')].find(x => x.querySelector('.dtQText').textContent === t);
    qe('Passband scheme').dispatchEvent(new PointerEvent('pointerenter'));
    o.bwFolgt = qe('Like panadapter').querySelector('.dtQHaken').textContent;
    qe('Night').click();
    o.bwSchema = JSON.parse(localStorage.getItem('handfunke.bw') || '{}').schema;
    // ✕ schliesst, „+" holt zurueck
    p.querySelector('.dtFkZu').click(); o.zu = p.getBoundingClientRect().height === 0;
    document.querySelector('.dtPlus').click();
    const e = [...document.querySelectorAll('.dtPlusEintrag')].find(x => /Bandwidth/i.test(x.textContent));
    o.plus = !!e; if (e) { e.click(); } o.wieder = p.getBoundingClientRect().height > 0;
    localStorage.removeItem('handfunke.bw'); return o;`);
  pruefe('Panel da, ueber dem Panadapter, 205 px', r.da && r.ueberPan && r.hoehe === 205, r.hoehe + ' ' + r.ueberPan);
  pruefe('Titel „Bandwidth Filter"', r.titel === 'Bandwidth Filter', r.titel);
  pruefe('Zahlen aus dem Server (100 / 2400 / 2500)', r.start && r.start.join('|') === '100 Hz|2400 Hz|2500 Hz', r.start && r.start.join('|'));
  pruefe('WIDTH 1800 haelt LOW', r.breite.join('|') === '100 Hz|1800 Hz|1900 Hz', r.breite.join('|') + ' ' + r.draht);
  pruefe('HIGH-Griff ziehen setzt die Kante (10-Hz-Schritte)', r.gezogen > 1900 && r.gezogen % 10 === 0, String(r.gezogen));
  pruefe('VAR 1 fuellt sich beim Ziehen', /k$|^\d+$/.test(r.var1), r.var1);
  pruefe('VAR 2 per Rechtsklick abgelegt und zurueckgeholt', /k$|^\d+$/.test(r.var2) && r.zurueck.includes(String(r.gezogen)), r.var2 + ' ' + r.zurueck);
  pruefe('SPAN schaltet AUTO → 4/10/20/40 kHz → AUTO', r.span === '4 kHz|10 kHz|20 kHz|40 kHz|AUTO', r.span);
  pruefe('LSB: LOW = nahe Kante ohne Vorzeichen', r.lsb[0] === '100 Hz', r.lsb.join(' '));
  pruefe('⚙ Passband scheme: Grund „Like panadapter", Night gemerkt', r.bwFolgt === '✓' && r.bwSchema === 'Night', r.bwFolgt + ' ' + r.bwSchema);
  pruefe('✕ schliesst, „+" holt es zurueck', r.zu && r.plus && r.wieder);
}

// ── 6. Kopfregler ──────────────────────────────────────────────────────────
console.log('\nKopfregler (Lautstaerke)\n');
{
  const r = await js(`const sp = document.querySelector('.dtMaster .dtMTrack'); const b = sp.getBoundingClientRect();
    const ev = (t, f) => new PointerEvent(t, { bubbles: true, clientX: b.left + b.width * f, clientY: b.top + b.height / 2, pointerId: 9, isPrimary: true, button: 0, buttons: 1 });
    sp.dispatchEvent(ev('pointerdown', 0.25)); sp.dispatchEvent(ev('pointermove', 0.25)); sp.dispatchEvent(ev('pointerup', 0.25));
    await new Promise(r => setTimeout(r, 700));
    const a = Number(document.querySelector('.dtMaster .dtMWert').textContent);
    sp.dispatchEvent(ev('pointerdown', 0.8)); sp.dispatchEvent(ev('pointermove', 0.8)); sp.dispatchEvent(ev('pointerup', 0.8));
    await new Promise(r => setTimeout(r, 700));
    const c = Number(document.querySelector('.dtMaster .dtMWert').textContent);
    return { a, c };`);
  pruefe('Zeiger bei 25 % -> etwa 25', Math.abs(r.a - 25) <= 3, String(r.a));
  pruefe('Zeiger bei 80 % -> etwa 80', Math.abs(r.c - 80) <= 3, String(r.c));
}

// ── 7. Punkte beim Umschalten Notebook ↔ Handy ──────────────────────────────
console.log('\nUmschalten Notebook ↔ Handy\n');
{
  await groesse(390, 844, true);
  await warte(2500);
  const h = await js(`return { nb: document.body.classList.contains('nb'), p: window.__link.st.spektrumPunkte };`);
  pruefe('Handy: keine Notebook-Fassung', !h.nb);
  pruefe('Handy: 373 Punkte', h.p === 373, String(h.p));
  await groesse(1440, 900);
  await warte(2500);
  const n = await js(`return { nb: document.body.classList.contains('nb'), p: window.__link.st.spektrumPunkte,
    comb: !!document.querySelector('#dtRechts .dtPnl .dtAgcWahl') };`);
  pruefe('zurueck: Notebook-Fassung', n.nb);
  pruefe('zurueck: 1024 Punkte', n.p === 1024, String(n.p));
  pruefe('zurueck: Combined vollstaendig neu gebaut', n.comb);
}

// ── 7b. Stehwelle und S-Meter wie NeedleInstrument (Runde 94) ─────────────
// Vorlage: NeedleInstrument/InstrumentPainter am Mac, offscreen gerendert.
console.log('\nStehwelle und S-Meter wie am Mac\n');
{
  // 1200 hoch: dort stehen die Instrumente in ihrer natuerlichen Groesse.
  // Bei 900 und offener FT8-Liste schrumpfen sie wie NeedleInstrument bis
  // 110 px (minimumSizeHint, R106) -- dann gilt das Seitenverhaeltnis nicht.
  await groesse(1440, 1200); await warte(800);
  const z = await js(`const sv = document.getElementById('swrSvg'), gs = document.getElementById('gaugeSvg');
    const lampe = [...sv.querySelectorAll('path')].find(p => (p.getAttribute('fill') || '').includes('lampe'));
    const rot = [...sv.querySelectorAll('line')].filter(l => l.getAttribute('stroke') === '#a86b6d');
    const zeiger = [...gs.querySelectorAll('line')].find(l => l.getAttribute('stroke-width') === '2.2');
    const nabe = gs.querySelector('circle');
    const r = gs.getBoundingClientRect();
    return { lampe: lampe ? lampe.getAttribute('d') : '', rot: rot.length,
      zeiger: !!zeiger, nabe: nabe && nabe.getAttribute('r'),
      seiten: r.width / r.height, wert: getComputedStyle(document.getElementById('sval')).color };`);
  pruefe('Lampe als Halbkreis mit gerader Unterkante (paintBacklight)', /Z$/.test(z.lampe) && z.lampe.includes(' A '), z.lampe);
  pruefe('keine Schwellenmarke auf der Stehwelle (paintTrough)', z.rot === 0, String(z.rot));
  pruefe('Zeiger 2,2 breit (paintNeedle)', z.zeiger);
  pruefe('Nabe Radius 5 (paintHub)', z.nabe === '5', z.nabe);
  pruefe('Bild im Seitenverhaeltnis der Mac-viewBox', Math.abs(z.seiten - 314.5 / 182.5) < 0.02, z.seiten.toFixed(3));
  pruefe('Wert in kAmberText #d8a55f', z.wert === 'rgb(216, 165, 95)', z.wert);
}

// ── 7c. Mindestmasse der linken Spalte wie am Mac (Runde 106) ─────────────
// Ft8Applet m_list->setMinimumHeight(120), QTableView minimumSizeHint 90,
// NeedleInstrument minimumSizeHint 110: bei 900 px Hoehe und offener
// FT8-Liste behaelt jedes Panel sein Mindestmass, keines ueberlappt.
console.log('\nMindestmasse links (FT8 offen, 900 px)\n');
{
  await groesse(1440, 900); await warte(800);
  const m = await js(`const f = document.getElementById('ft8Feld');
    const h = (q) => { const e = document.querySelector(q); return e ? Math.round(e.getBoundingClientRect().height) : -1; };
    const pan = [...document.querySelectorAll('#dtLinks .schicht')].filter(e => e.offsetParent && !e.closest('#dtRotorLog'))
      .map(e => e.getBoundingClientRect()).sort((a, b) => a.top - b.top);
    let ueber = 0; for (let i = 1; i < pan.length; i++) { if (pan[i].top < pan[i - 1].bottom - 1) { ueber++; } }
    return { offen: !f.hidden, ft8: h('#ft8Feld .ft8Liste'), spots: h('#dtLinks .dtSpotListe'),
      swr: h('#swrSvg'), s: h('#gaugeSvg'), ueber, n: pan.length };`);
  pruefe('FT8-Feld offen', m.offen);
  pruefe('FT8-Liste mindestens 120 px (Ft8Applet)', m.ft8 >= 120, `${m.ft8} px`);
  pruefe('Spot-Liste mindestens 90 px (QTableView)', m.spots >= 90, `${m.spots} px`);
  pruefe('Instrumente mindestens 110 px (NeedleInstrument)', m.swr >= 110 && m.s >= 110, `${m.swr}/${m.s} px`);
  pruefe('keine Panels uebereinander', m.ueber === 0 && m.n >= 4, `${m.ueber} von ${m.n}`);
}

// ── 7b. Rotor / Log zu niedrig: Zeilen abwerfen wie updateCompactness (R152)
console.log('\nRotor / Log bei wenig Hoehe\n');
{
  const mess = async (w, h) => {
    await groesse(w, h); await warte(1300);
    return js(`const c = document.querySelector('#dtRechts .dtPnl');
      c.querySelector('.dtReiter[data-reiter="rl"]').click();
      await new Promise(z => setTimeout(z, 700));
      const rl = document.getElementById('dtRotorLog');
      const raus = Math.max(...[...rl.children].filter(k => k.offsetParent).map(k => k.getBoundingClientRect().bottom)) - c.getBoundingClientRect().bottom;
      const weg = [...rl.querySelectorAll('.dtAbgeworfen')].map(k => k.className.split(' ')[k.className.includes('dtLogPnl') ? 2 : 0]).join(',');
      const rose = document.querySelector('#dtRotorLog #kompassBox').getBoundingClientRect().height;
      const r = { raus: Math.round(raus), weg, rose: Math.round(rose), ruf: !!document.querySelector('#dtRotorLog .dtRlRuf').offsetParent };
      c.querySelector('.dtReiter[data-reiter="rx"]').click();
      return r;`);
  };
  const eng = await mess(1440, 600);
  pruefe('600 px: nichts ragt aus dem Combined', eng.raus <= 0, JSON.stringify(eng));
  // Reihenfolge wie m_shedOrder: das Abgeworfene ist immer ein Anfang dieser Liste.
  const ordnung = ['dtLogPnl', 'dtRlLogQso', 'dtRlRapport', 'dtRlKarte', 'dtRlGitter', 'dtRlRuf', 'qsoMeldung', 'dtRotorKnoepfe'];
  const wegL = eng.weg ? eng.weg.split(',') : [];
  const praefix = wegL.length > 0 && ordnung.slice(0, wegL.length).every((n) => wegL.includes(n));
  pruefe('600 px: abgeworfen in der Mac-Reihenfolge (Liste zuerst), Rufzeichen und Rose bleiben', praefix && eng.ruf && eng.rose > 150, JSON.stringify(eng));
  const weit = await mess(1440, 900);
  pruefe('900 px: alle Zeilen wieder da', weit.weg === '' && weit.raus <= 0, JSON.stringify(weit));
}

// ── 8. Leistung bei 1024 Punkten ───────────────────────────────────────────
console.log('\nLeistung bei 1024 Punkten (5 s)\n');
{
  await cdp('Performance.enable');
  const m0 = Object.fromEntries((await cdp('Performance.getMetrics')).result.metrics.map((x) => [x.name, x.value]));
  const r = await js(`const t = []; let last = performance.now(); const ende = last + 5000;
    await new Promise(fertig => { const f = (now) => { t.push(now - last); last = now; now < ende ? requestAnimationFrame(f) : fertig(); }; requestAnimationFrame(f); });
    t.sort((a, b) => a - b);
    return { n: t.length, median: t[Math.floor(t.length / 2)], p95: t[Math.floor(t.length * 0.95)], punkte: window.__link.st.spektrumPunkte };`);
  const m1 = Object.fromEntries((await cdp('Performance.getMetrics')).result.metrics.map((x) => [x.name, x.value]));
  const last = (m1.TaskDuration - m0.TaskDuration) / (m1.Timestamp - m0.Timestamp);
  console.log(`        ${r.n} Bilder, Abstand Median ${r.median.toFixed(1)} ms, 95 % ${r.p95.toFixed(1)} ms, Hauptfaden ${(last * 100).toFixed(0)} % belegt`);
  pruefe('bei 1024 Punkten gemessen', r.punkte === 1024);
  pruefe('Bildtakt fluessig (Median unter 20 ms)', r.median < 20, r.median.toFixed(1));
  pruefe('Hauptfaden nicht ausgelastet (unter 60 %)', last < 0.6, (last * 100).toFixed(0) + ' %');
}

console.log('');
pruefe('kein Laufzeitfehler im ganzen Lauf', laufzeitFehler.length === 0, laufzeitFehler.slice(0, 4).join(' // '));
ws.close();
aufraeumen();
console.log(fehler ? `\n${fehler} Fehler.` : '\nAlles gruen.');
process.exit(fehler ? 1 : 0);
