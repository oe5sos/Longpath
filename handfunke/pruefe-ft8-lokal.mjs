#!/usr/bin/env node
// Pruefstand fuer ft8-lokal.js (2026-12-07): schneidet die App den Ton an
// der UTC-Fenstergrenze, und werden Funde zu Zeilen wie spot_zeile:?
//
//     node pruefe-ft8-lokal.mjs
import { Ft8Lokal, absender, anMich, DT_NENN_S } from './ft8-lokal.js';

let fehler = 0;
const pruefe = (name, ok, text = '') => {
  if (ok) { console.log(`  ok    ${name}`); }
  else { console.log(`  FEHLT ${name}${text ? ': ' + text : ''}`); fehler++; }
};

console.log('Absender');
for (const [t, r] of [['CQ OE5SOS JN78', 'OE5SOS'], ['CQ DX OE5SOS JN78', 'OE5SOS'],
  ['CQ POTA DL1ABC JO31', 'DL1ABC'], ['DL1ABC OE5SOS -12', 'OE5SOS'],
  ['OE5SOS <DL1ABC/P> R-07', 'DL1ABC/P'], ['TNX 73 GL', '']]) {
  pruefe(`${t} -> ${r || '(keiner)'}`, absender(t) === r, absender(t));
}

console.log('\nSchnitt an der Fenstergrenze');
{
  // Uhr von Hand: 1 Probe = 1/12000 s. Jede Probe traegt ihren Index, so
  // sieht man genau, welche im Fenster landen.
  let uhr = 1_800_000_000_000 - 3000;     // 3 s vor einer 15-s-Grenze
  const grenzeA = 1_800_000_000_000;
  const gesendet = [];
  const lokal = new Ft8Lokal({
    jetzt: () => uhr,
    worker: () => ({ postMessage: (m) => gesendet.push(m) }),
  });
  lokal.stellen('FT8', 14074000);
  clearTimeout(lokal.uhr);
  pruefe('Worker gleich beim Einschalten angelegt', lokal.arbeiter !== null);
  lokal._ergebnis({ bereit: true });
  let idx = 0;
  // 20 s Ton in 100-ms-Happen; die Uhr laeuft mit.
  for (let i = 0; i < 200; i++) {
    const v = new Float32Array(1200);
    for (let j = 0; j < v.length; j++) { v[j] = idx++; }
    uhr += 100;
    lokal.ton12k(v, 12000, 1);
    if (uhr === grenzeA + 15000 + 400) { lokal._fensterZu(grenzeA + 15000); clearTimeout(lokal.uhr); }
  }
  pruefe('ein Fenster an den Worker', gesendet.length === 1, String(gesendet.length));
  pruefe('Wache laeuft, solange die Antwort fehlt', lokal.belegt && lokal.wache !== null);
  const p = gesendet[0] && gesendet[0].proben;
  // Die Grenze grenzeA liegt bei Probe 3 s * 12000 = 36000 (Uhr startet 3 s davor
  // und die erste Probe gehoert zu uhr+0..100 ms).
  pruefe('15 s lang', p && p.length === 180000, p && p.length);
  pruefe('beginnt an der Grenze (±1 Probe)', p && Math.abs(p[0] - 36000) <= 1, p && p[0]);
  pruefe('Modus und Dial reisen mit', gesendet[0] && gesendet[0].modus === 'FT8' && gesendet[0].dial === 14074000);
  // Ergebnis zurueck: wird zur Zeile.
  lokal._ergebnis({ modus: 'FT8', dial: 14074000, grenze: grenzeA + 15000,
    funde: [{ text: 'CQ OE5SOS JN78', freqHz: 1234.4, dtS: 0.26, snrDb: -11.6 },
            { text: 'TNX 73 GL', freqHz: 900, dtS: 0, snrDb: -5 }] });
  pruefe('Antwort gibt frei und raeumt die Wache', !lokal.belegt && lokal.wache === null);
  const z = lokal.spotZeilen('LONGPATH', 14074000);
  pruefe('ein Fund mit Rufzeichen wird Zeile', z.length === 1, JSON.stringify(z));
  pruefe('Zeile wie spot_zeile:', z[0] && z[0].ruf === 'OE5SOS' && z[0].hz === 14075234 && z[0].snr === -12
         && z[0].dt === 0.3 && z[0].kommentar === 'FT8 CQ OE5SOS JN78' && z[0].quelle === 'LONGPATH', JSON.stringify(z[0]));
  pruefe('anderer Dial: nicht in der Liste', lokal.spotZeilen('LONGPATH', 7074000).length === 0);
  uhr += 121000;
  pruefe('nach 120 s weg', lokal.spotZeilen('LONGPATH', 14074000).length === 0);
}

console.log('\nEin Rufzeichen eine Zeile');
{
  let uhr = 1_800_000_000_000;
  const lokal = new Ft8Lokal({ jetzt: () => uhr, worker: () => ({ postMessage: () => {} }) });
  lokal._ergebnis({ modus: 'FT8', dial: 14074000, grenze: uhr - 1000, funde: [
    { text: 'CQ OE5SOS JN78', freqHz: 1000, dtS: 0, snrDb: -15 },
    { text: 'CQ OE5SOS JN78', freqHz: 2000, dtS: 0, snrDb: -8 },
    { text: 'CQ DL1ABC JO50', freqHz: 1500, dtS: 0, snrDb: -12 }] });
  let z = lokal.spotZeilen('LONGPATH', 14074000);
  pruefe('im Fenster: je Ruf eine Zeile', z.length === 2, JSON.stringify(z.map((x) => x.ruf)));
  pruefe('im Fenster: der staerkste', (z.find((x) => x.ruf === 'OE5SOS') || {}).hz === 14076000);
  lokal._ergebnis({ modus: 'FT8', dial: 14074000, grenze: uhr + 14000, funde: [
    { text: 'DL1ABC OE5SOS RR73', freqHz: 900, dtS: 0, snrDb: -20 }] });
  z = lokal.spotZeilen('LONGPATH', 14074000);
  pruefe('naechstes Fenster: der juengste ersetzt', z.length === 2 && (z.find((x) => x.ruf === 'OE5SOS') || {}).hz === 14074900);
}

console.log('\nAn mich');
{
  pruefe('mein Ruf vorne', anMich('OE5SOS DL1ABC JN58', 'oe5sos'));
  pruefe('mein Ruf hinten', anMich('DL1ABC OE5SOS RR73', 'OE5SOS'));
  pruefe('in Spitzklammern', anMich('<OE5SOS> DL1ABC 599', 'OE5SOS'));
  pruefe('nur Teil eines Wortes: nein', !anMich('OE5SOSX DL1ABC JN58', 'OE5SOS'));
  pruefe('ohne eigenes Rufzeichen: nein', !anMich('OE5SOS DL1ABC JN58', ''));
  let uhr = 1_800_000_000_000;
  const lokal = new Ft8Lokal({ jetzt: () => uhr, worker: () => ({ postMessage: () => {} }) });
  lokal._ergebnis({ modus: 'FT8', dial: 14074000, grenze: uhr - 1000, funde: [
    { text: 'OE5SOS DL1ABC JN58', freqHz: 1000, dtS: 0, snrDb: -15 },
    { text: 'CQ PJ4/K1ABC FK52', freqHz: 2000, dtS: 0, snrDb: -8 }] });
  const z = lokal.spotZeilen('LONGPATH', 14074000, 'OE5SOS');
  pruefe('Zeile traegt anMich', (z.find((x) => x.ruf === 'DL1ABC') || {}).anMich === true
         && (z.find((x) => x.ruf === 'PJ4/K1ABC') || {}).anMich === false, JSON.stringify(z.map((x) => [x.ruf, x.anMich])));
}

console.log('\nWorker antwortet nicht');
{
  let uhr = 1_800_000_000_000;
  let angelegt = 0, beendet = 0;
  const lokal = new Ft8Lokal({ jetzt: () => uhr,
    worker: () => { angelegt++; return { postMessage: () => {}, terminate: () => { beendet++; } }; } });
  lokal.stellen('FT8', 14074000); clearTimeout(lokal.uhr);
  lokal.ton12k(new Float32Array(12000 * 20), 12000, 1);
  lokal._fensterZu(uhr); clearTimeout(lokal.uhr);
  pruefe('vor „bereit" nichts senden', !lokal.belegt);
  lokal._ergebnis({ bereit: true });
  lokal._fensterZu(uhr); clearTimeout(lokal.uhr);
  pruefe('nach „bereit" gesendet', lokal.belegt);
  clearTimeout(lokal.wache); lokal._arbeiterWeg();
  pruefe('Wache: frei, alter Worker beendet', !lokal.belegt && beendet === 1 && lokal.arbeiter === null);
  lokal._fensterZu(uhr); clearTimeout(lokal.uhr);
  pruefe('naechstes Fenster legt neu an', angelegt === 2);
}

console.log('\nLuecke im Ton');
{
  let uhr = 1_800_000_000_000;
  const lokal = new Ft8Lokal({ jetzt: () => uhr, worker: () => ({ postMessage: () => {} }) });
  lokal.stellen('FT8', 14074000); clearTimeout(lokal.uhr);
  lokal.ton12k(new Float32Array(12000 * 20), 12000, 1);
  uhr += 5000;  // 5 s nichts mehr gekommen
  pruefe('kein Fenster, wenn der Ton stockt', lokal.fenster(uhr - 400) === null);
}

console.log('\n48 kHz Ton');
{
  let uhr = 1_800_000_000_000;
  const lokal = new Ft8Lokal({ jetzt: () => uhr });
  lokal.stellen('FT8', 1); clearTimeout(lokal.uhr);
  const n = lokal.ton12k(new Int16Array(4800).fill(16384), 48000, 1);
  pruefe('48 kHz auf 12 kHz (Faktor 4)', n === 1200, n);
  pruefe('Int16 skaliert', Math.abs(lokal.ton[0] - 0.5) < 1e-6, lokal.ton[0]);
}

console.log('\nLaufzeitausgleich (Runde 109)');
{
  let uhr = 1_800_000_000_000;
  const lokal = new Ft8Lokal({ jetzt: () => uhr, worker: () => ({ postMessage: () => {} }) });
  const periode = (dts, modus = 'FT8', versatzMs = lokal.laufzeitMs) => lokal._ergebnis({
    modus, dial: 14074000, grenze: uhr, versatzMs,
    funde: dts.map((dtS, i) => ({ text: `CQ DL${i}ABC JO50`, freqHz: 500 + 100 * i, dtS, snrDb: -10 })) });
  const L = 0.30, nenn = DT_NENN_S.FT8;
  periode([nenn + L, nenn + L + 0.1, nenn + L - 0.1]);
  periode([nenn + L, nenn + L]);
  pruefe('vor drei Perioden kein Ausgleich', lokal.laufzeitMs === 0, lokal.laufzeitMs);
  periode([nenn + L, nenn + L + 0.05, nenn + 2.4]);   // eine Station mit schiefer Uhr
  pruefe('nach drei Perioden: 300 ms', Math.abs(lokal.laufzeitMs - 300) <= 10, lokal.laufzeitMs);
  // Mit Ausgleich geschnitten: der Fund kommt beim Nennwert an und die
  // Schaetzung bleibt stehen (kein Weglaufen durch Rueckkopplung).
  for (let i = 0; i < 6; i++) { periode([nenn, nenn + 0.02, nenn - 0.02], 'FT8', 300); }
  pruefe('mit Ausgleich gezeigt: bleibt stehen', Math.abs(lokal.laufzeitMs - 300) <= 10, lokal.laufzeitMs);
  pruefe('angezeigtes DT = Nennwert', lokal.zeilen.every((z) => Math.abs(z.dt - Math.round(nenn * 10) / 10) <= 0.1),
    JSON.stringify(lokal.zeilen.map((z) => z.dt)));
  // FT4 nach FT8: die Laufzeit gehoert zur Leitung, nicht zur Betriebsart.
  for (let i = 0; i < 8; i++) { periode([DT_NENN_S.FT4, DT_NENN_S.FT4], 'FT4', 300); }
  pruefe('FT4 mit eigenem Nennwert: bleibt 300 ms', Math.abs(lokal.laufzeitMs - 300) <= 10, lokal.laufzeitMs);
  // Funde FRUEHER als der Nennwert: nie negativer Ausgleich.
  const fr = new Ft8Lokal({ jetzt: () => uhr, worker: () => ({ postMessage: () => {} }) });
  for (let i = 0; i < 4; i++) {
    fr._ergebnis({ modus: 'FT8', dial: 1, grenze: uhr, versatzMs: 0,
      funde: [{ text: 'CQ DL1ABC JO50', freqHz: 500, dtS: 0.2, snrDb: -5 }, { text: 'CQ DL2ABC JO50', freqHz: 900, dtS: 0.3, snrDb: -5 }] });
  }
  pruefe('fruehe Funde: Ausgleich 0', fr.laufzeitMs === 0, fr.laufzeitMs);
  // Eine Periode mit nur einem Fund zaehlt nicht.
  const ei = new Ft8Lokal({ jetzt: () => uhr, worker: () => ({ postMessage: () => {} }) });
  for (let i = 0; i < 5; i++) {
    ei._ergebnis({ modus: 'FT8', dial: 1, grenze: uhr, versatzMs: 0,
      funde: [{ text: 'CQ DL1ABC JO50', freqHz: 500, dtS: 1.5, snrDb: -5 }] });
  }
  pruefe('Einzelfunde: kein Ausgleich', ei.laufzeitMs === 0, ei.laufzeitMs);
}

console.log('\nSchnitt mit Laufzeit');
{
  // Wie oben, aber jede Probe kommt 300 ms nach ihrer Empfangszeit an.
  let uhr = 1_800_000_000_000 - 3000 + 300;
  const grenzeA = 1_800_000_000_000;
  const gesendet = [];
  const lokal = new Ft8Lokal({ jetzt: () => uhr, worker: () => ({ postMessage: (m) => gesendet.push(m) }) });
  lokal.stellen('FT8', 14074000); clearTimeout(lokal.uhr);
  lokal._ergebnis({ bereit: true });
  lokal.laufzeitMs = 300;
  lokal._planen();
  const wartet = lokal.naechsteGrenze;
  clearTimeout(lokal.uhr);
  let idx = 0;
  for (let i = 0; i < 200; i++) {
    const v = new Float32Array(1200);
    for (let j = 0; j < v.length; j++) { v[j] = idx++; }
    uhr += 100;
    lokal.ton12k(v, 12000, 1);
    if (uhr === grenzeA + 15000 + 400 + 300) { lokal._fensterZu(grenzeA + 15000); clearTimeout(lokal.uhr); }
  }
  const p = gesendet[0] && gesendet[0].proben;
  pruefe('Fenster beginnt an der echten Grenze (±1 Probe)', p && Math.abs(p[0] - 36000) <= 1, p && p[0]);
  pruefe('der Ausgleich reist mit', gesendet[0] && gesendet[0].versatzMs === 300);
  pruefe('Grenze geplant', wartet === grenzeA, wartet);
}

console.log(fehler ? `\n${fehler} FEHLT` : '\nalles ok');
process.exit(fehler ? 1 : 0);
