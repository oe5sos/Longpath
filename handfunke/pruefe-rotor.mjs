#!/usr/bin/env node
// Pruefstand fuer den Rotor auf der Seite.
//
// Am anderen Ende steht ein Mast. Zwei Fehler sind hier moeglich, und beide
// merkt man erst, wenn die Antenne falsch steht:
//
//   * Der Winkel wird falsch herum oder mit falschem Nullpunkt gerechnet.
//     Nord muss OBEN sein und im Uhrzeigersinn gezaehlt werden -- `atan2(y,x)`
//     waere Ost = 0 und gegen den Uhrzeigersinn, und das sieht auf einer
//     runden Scheibe genauso plausibel aus.
//   * Ein Tipp dreht sofort. Auf einem Telefon in der Hosentasche ist das
//     eine schlechte Idee.
//
//     node pruefe-rotor.mjs

import { standLesen, zustandText, fehlerText, peilungAus, peilungLesen, rufEingabe, istLocator, Sicherung,
         GETRENNT, VERBINDET, BEREIT, DREHT, FEHLER, zieleLesen, zielMenue, statusZeile } from './rotor.js';

let fehler = 0;
const pruefe = (name, ok, text = '') => {
  if (ok) { console.log(`  ok    ${name}`); }
  else { console.log(`  FEHLT ${name}${text ? ': ' + text : ''}`); fehler++; }
};

console.log('Stand lesen\n');
{
  const s = standLesen(['143.5', 'bereit', '1']);
  pruefe('Grad, Zustand und Frische kommen an',
         s.grad === 143.5 && s.zustand === BEREIT && s.frisch === true);
  pruefe('nicht frisch wird nicht verschluckt',
         standLesen(['10', 'bereit', '0']).frisch === false);
  pruefe('ueber 360 wird eingefangen', standLesen(['370', 'bereit', '1']).grad === 10);
  pruefe('negativ wird eingefangen', standLesen(['-10', 'bereit', '1']).grad === 350);
  pruefe('ohne Zahl -> null', standLesen(['', 'bereit', '1']) === null);
  pruefe('Unfug -> null', standLesen(['abc']) === null);
  // Der Zustand kommt als Name, nicht als Nummer. Beides sieht in einer
  // Protokollzeile gleich harmlos aus -- darum beides hier festgehalten.
  pruefe('Grossschreibung und Rand werden eingefangen',
         standLesen(['143.5', ' Dreht ', '1']).zustand === DREHT);
  pruefe('ohne Zustand -> getrennt, nicht bereit',
         standLesen(['143.5', '', '1']).zustand === GETRENNT);
  pruefe('eine ZAHL ist kein Zustand mehr',
         standLesen(['143.5', '2', '1']).zustand !== BEREIT);
}

console.log('\nWas darunter steht');
{
  pruefe('bereit und frisch -> nichts',
         zustandText({ grad: 0, zustand: BEREIT, frisch: true }) === '');
  pruefe('bereit, aber alt -> sagt es',
         /VORHIN/.test(zustandText({ grad: 0, zustand: BEREIT, frisch: false })));
  pruefe('dreht -> sagt es', /DREHT/.test(zustandText({ zustand: DREHT })));
  pruefe('getrennt -> sagt es', /NICHT VERBUNDEN/.test(zustandText({ zustand: GETRENNT })));
  pruefe('Fehler -> sagt es', /FEHLER/.test(zustandText({ zustand: FEHLER })));
  pruefe('gar kein Rotor -> sagt es', /KEIN ROTOR/.test(zustandText(null)));
  pruefe('verbindet -> sagt es', /VERBINDET/.test(zustandText({ zustand: VERBINDET })));
  // Vorher fiel jeder unbekannte Zustand in denselben Zweig wie "bereit"
  // und zeigte bei frischer Stellung GAR NICHTS -- ein unbekannter Zustand
  // las sich also wie "alles in Ordnung". Am anderen Ende haengt ein Mast.
  pruefe('ein unbekannter Zustand wird gesagt, nicht verschluckt',
         /UNBEKANNT/.test(zustandText({ zustand: 'nochniegesehen', frisch: true })));
  pruefe('und eine alte Nummer gilt als unbekannt',
         /UNBEKANNT/.test(zustandText({ zustand: '3', frisch: true })));
}

console.log('\nWas bei einer Ablehnung dasteht');
{
  // „nicht freigegeben" ist richtig und reicht nicht: auf einem Telefon
  // steht man vor einer Scheibe, die sich nicht dreht, und weiss nicht, ob
  // der Rotor kaputt ist, das Netz weg ist oder ein Schalter fehlt.
  const t = fehlerText('nicht freigegeben');
  pruefe('die Ablehnung sagt, dass es die Freigabe ist', /NICHT FREIGEGEBEN/.test(t));
  pruefe('und wo der Schalter sitzt', /TCI Server/.test(t) && /Setup/.test(t));
  pruefe('Gross-/Kleinschreibung des Servers ist egal',
         /TCI Server/.test(fehlerText('Nicht Freigegeben')));

  pruefe('eine unbrauchbare Peilung wird als solche gesagt',
         /PEILUNG UNBRAUCHBAR/.test(fehlerText('peilung unbrauchbar')));
  // Ein Grund, den diese Seite nicht kennt, wird GEZEIGT und nicht durch
  // ein allgemeines „abgelehnt" ersetzt -- sonst geht die einzige Spur
  // verloren, die es gibt.
  pruefe('ein unbekannter Grund wird durchgereicht',
         fehlerText('irgendwas neues') === 'IRGENDWAS NEUES');
  pruefe('ohne Grund steht wenigstens, dass abgelehnt wurde',
         fehlerText('') === 'ABGELEHNT' && fehlerText(undefined) === 'ABGELEHNT');
}

console.log('\nDie Peilung unter dem Finger');
{
  // Nord ist OBEN, gezaehlt im Uhrzeigersinn. y zeigt nach unten.
  pruefe('oben = 0 (Nord)',   peilungAus(0, -100) === 0);
  pruefe('rechts = 90 (Ost)', peilungAus(100, 0) === 90);
  pruefe('unten = 180 (Sued)', peilungAus(0, 100) === 180);
  pruefe('links = 270 (West)', peilungAus(-100, 0) === 270);
  pruefe('oben rechts = 45',  peilungAus(70, -70) === 45);
  pruefe('oben links = 315',  peilungAus(-70, -70) === 315);

  // Gegenprobe: mit atan2(y,x) waere rechts = 0 und unten = 90. Genau das
  // darf NICHT herauskommen -- auf einer runden Scheibe sieht es gleich aus.
  pruefe('rechts ist NICHT 0 (der verdrehte Nullpunkt)', peilungAus(100, 0) !== 0);
  pruefe('unten ist NICHT 90 (die verdrehte Zaehlrichtung)', peilungAus(0, 100) !== 90);

  pruefe('zu nah an der Mitte -> keine Peilung', peilungAus(2, -3) === null);
  pruefe('genau in der Mitte -> keine Peilung', peilungAus(0, 0) === null);
  pruefe('immer 0..359', [[1,-1],[-1,1],[0,-1],[-0.001,-100]]
           .every(([x,y]) => { const g = peilungAus(x*100, y*100); return g >= 0 && g < 360; }));
}

console.log('\nDie Sicherung');
{
  const s = new Sicherung();
  pruefe('ohne Wahl dreht nichts', s.bestaetige(1000) === null);

  s.waehle(270, 1000);
  pruefe('gewaehlt gilt', s.gilt(1500) === true);
  pruefe('bestaetigen gibt das Ziel frei', s.bestaetige(1500) === 270);
  pruefe('und danach ist wieder zu', s.bestaetige(1600) === null);

  // Eine Wahl von vorhin gehoert dem Finger von vorhin.
  const s2 = new Sicherung({ haltbarMs: 15000 });
  s2.waehle(90, 0);
  pruefe('nach 15 s gilt sie noch', s2.gilt(15000) === true);
  pruefe('nach 16 s nicht mehr', s2.gilt(16000) === false);
  pruefe('und bestaetigen dreht dann nicht', s2.bestaetige(16000) === null);

  const s3 = new Sicherung();
  pruefe('unsinnige Peilung wird nicht gewaehlt', s3.waehle(NaN, 0) === false);
  pruefe('360 wird nicht gewaehlt (0 ist Nord)', s3.waehle(360, 0) === false);
  pruefe('negativ wird nicht gewaehlt', s3.waehle(-1, 0) === false);
  pruefe('und dann steht auch nichts bereit', s3.bestaetige(0) === null);
  pruefe('0 Grad ist eine gueltige Wahl', s3.waehle(0, 0) === true);
  pruefe('und wird auch so herausgegeben', s3.bestaetige(10) === 0);
}

// ── Peilung zu einem Rufzeichen (2026-11-26) ─────────────────────────────
{
  // rotor_peilung:<ruf>,<kurz>,<km>,<land>,<lang>,<kurzFrei>,<langFrei>;
  const p = peilungLesen(['ja1qrs', '42.4', '9152', 'Japan', '222.4', '0', '1']);
  pruefe('Peilung gelesen, Rufzeichen gross', p && p.ruf === 'JA1QRS');
  pruefe('kurzer und langer Weg auf ganze Grad', p && p.grad === 42 && p.lang === 222);
  pruefe('Entfernung und Land', p && p.km === 9152 && p.land === 'Japan');
  pruefe('gesperrter kurzer Weg bleibt gesperrt', p && p.kurzFrei === false && p.langFrei === true);
  const ohne = peilungLesen(['W1AW', '290.0', '6500', 'United States']);
  pruefe('ohne Angabe zum Bereich: beide gesperrt, langer Weg gerechnet',
         ohne && ohne.lang === 110 && !ohne.kurzFrei && !ohne.langFrei);
  pruefe('eine Peilung ueber 360 ist keine', peilungLesen(['X', '400', '1', 'A']) === null);
  pruefe('eine leere Peilung ist keine (nicht Nord)', peilungLesen(['X', '', '1', 'A']) === null);
  pruefe('Ablehnung wegen des Drehbereichs wird gesagt',
         /AUSSERHALB DES DREHBEREICHS/.test(fehlerText('ausserhalb des drehbereichs')));
}

// ── Rufzeichen oder Locator eintippen (2026-11-27) ───────────────────────
{
  const p = peilungLesen(['PM95TQ', '42.0', '9300', '', '222.0', '0', '1', 'locator']);
  pruefe('Locator: Quelle genau', p && p.quelle === 'locator' && p.land === '');
  const alt = peilungLesen(['JA1QRS', '42.4', '9152', 'Japan', '222.4', '0', '1']);
  pruefe('aeltere Longpath-Fassung ohne Quelle: Landesmitte', alt && alt.quelle === 'land');
  pruefe('Eingabe gross und ohne Leerzeichen', rufEingabe(' ja1 qrs ') === 'JA1QRS');
  pruefe('Portabel-Zusatz bleibt', rufEingabe('oe5sos/p') === 'OE5SOS/P');
  pruefe('Semikolon zerlegte die TCI-Zeile: abgelehnt', rufEingabe('A;rotor_to:90') === '');
  pruefe('Komma ebenso', rufEingabe('DL1,X') === '');
  pruefe('leer ist nichts', rufEingabe('  ') === '');
  pruefe('Locator erkannt', istLocator('jn78') && istLocator('IO91wm'));
  pruefe('Rufzeichen ist kein Locator', !istLocator('OE5SOS') && !istLocator('JA1QRS'));
}

{
  console.log('\nZiele der Rose (Runde 151)');
  const d = zieleLesen(['JA kurz', '40', '', '', 'Pfeil', '270.5', '', '', '180']);
  pruefe('vier Ziele, Park', d.ziele.length === 4 && d.ziele[0].grad === 40 && d.ziele[1].grad === null && d.ziele[2].grad === 270.5 && d.park === 180);
  const m = zielMenue(d, 30);
  const t = m.map((e) => (e === '-' ? '-' : e.t)).join('|');
  pruefe('Reihenfolge wie buildAimMenu', t === 'Peilen|-|JA kurz · 40°|Ziel 2 (leer)|Pfeil · 270.5°|Ziel 4 (leer)|-|Park · 180°|Gegenkurs (±180°)|-|Rotor-Einstellungen…', t);
  pruefe('Peilen: acht Richtungen', m[0].unter.map((e) => e.t).join(',') === 'N · 0°,NE · 45°,E · 90°,SE · 135°,S · 180°,SW · 225°,W · 270°,NW · 315°');
  pruefe('leeres Ziel: Hierhin zielen gesperrt', m[3].unter[0].aus === true && m[2].unter[0].grad === 40 && m[2].unter[1].aus === true);
  pruefe('Gegenkurs 30 -> 210', m[8].grad === 210 && !m[8].aus);
  const o = zielMenue(null, null);
  pruefe('ohne Antwort: alles leer, Gegenkurs ohne Ziel gesperrt', o[2].t === 'Ziel 1 (leer)' && o[7].t === 'Park (nicht gelernt)' && o[8].aus === true);
}

{
  console.log('\nStatuszeile wie setStatus (Runde 154)');
  const st = (z, name = 'rotctld x') => standLesen(['10', z, '1', name]);
  pruefe('Feld 4 = Name', st('bereit').name === 'rotctld x' && standLesen(['10', 'bereit', '1']).name === '');
  const a = statusZeile(null, st('bereit'));
  pruefe('verbunden: "Rotator connected — name"', a && a.text === 'Rotator connected — rotctld x' && !a.warn, JSON.stringify(a));
  pruefe('gleicher Zustand: nichts', statusZeile(st('bereit'), st('bereit')) === null);
  pruefe('verbindet', statusZeile(st('getrennt'), st('verbindet')).text === 'Connecting to rotctld x…');
  const g = statusZeile(st('bereit'), st('getrennt'));
  pruefe('getrennt als Warnung', g.text === 'Rotator disconnected' && g.warn);
  pruefe('dreht und fehler: nichts (wie am Mac)', statusZeile(st('bereit'), st('dreht')) === null && statusZeile(st('bereit'), st('fehler')) === null);
  const f0 = standLesen(['10', 'bereit', '1', 'x', '']), f1 = standLesen(['10', 'fehler', '1', 'x', 'Not turned — 200°']);
  const fz = statusZeile(f0, f1);
  pruefe('neue Fehlermeldung: "Rotator: …" als Warnung', fz && fz.text === 'Rotator: Not turned — 200°' && fz.warn, JSON.stringify(fz));
  pruefe('dieselbe Meldung nicht noch einmal', statusZeile(f1, f1) === null);
  pruefe('alte Meldung beim ersten Stand: Zustand statt Fehler', statusZeile(null, standLesen(['10', 'bereit', '1', 'x', 'alt'])).text === 'Rotator connected — x');
  pruefe('nach dem Drehen wieder "connected"', statusZeile(st('dreht'), st('bereit')).text === 'Rotator connected — rotctld x');
}

console.log(fehler === 0 ? '\nAlles gut.' : `\n${fehler} Punkt(e) offen.`);
process.exit(fehler === 0 ? 0 : 1);
