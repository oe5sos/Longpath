#!/usr/bin/env node
// Pruefstand: FT8-Liste aus den Spotzeilen (spots.js: ft8Liste, alterText).
//
//     node pruefe-ft8-liste.mjs

import { spotLesen, ft8Liste, alterText } from './spots.js';

let fehler = 0;
const pruefe = (name, ok, text = '') => {
  if (ok) { console.log(`  ok    ${name}`); }
  else { console.log(`  FEHLT ${name}${text ? ': ' + text : ''}`); fehler++; }
};

// So, wie Longpath sie schickt: spot_zeile:<nr>,<hz>,<ruf>,<mode>,<quelle>,<alter>
const z = [
  '0,14074350,ea1aaa,FT8,LONGPATH,40',
  '1,14074800,DL2BBB,FT8,LONGPATH,5',
  '2,14075200,IK4EEE,FT8,CLUSTER,2',      // fremd gehoert: nicht in die Liste
  '3,14075600,OE3CCC,CW,LONGPATH,1',      // kein FT8
  '4,14076100,DL2BBB,FT8,LONGPATH,70',    // dasselbe Rufzeichen, aelter
  '5,14074900,F4DDD,FT4,LONGPATH,5',
  '6,14077000,G0EEE,FT8,LONGPATH,130',
].map((s) => spotLesen(s.split(',')));

const l = ft8Liste(z, 14074000);
pruefe('nur eigene FT8/FT4-Funde', l.every((x) => ['FT8', 'FT4'].includes(x.mode)) && !l.some((x) => x.ruf === 'IK4EEE' || x.ruf === 'OE3CCC'));
pruefe('je Rufzeichen einmal', l.filter((x) => x.ruf === 'DL2BBB').length === 1);
pruefe('der frischere Fund gewinnt', l.find((x) => x.ruf === 'DL2BBB').df === 800);
pruefe('neueste oben', l[0].alterSek === 5 && l[l.length - 1].ruf === 'G0EEE', l.map((x) => x.ruf).join(' '));
pruefe('Gleichstand: naeher an der Dial-Frequenz zuerst', l[0].ruf === 'DL2BBB' && l[1].ruf === 'F4DDD', l.map((x) => x.ruf).join(' '));
pruefe('Rufzeichen gross', l.some((x) => x.ruf === 'EA1AAA'));
pruefe('Delta f zur Dial-Frequenz', l.find((x) => x.ruf === 'EA1AAA').df === 350);
pruefe('ohne Dial-Frequenz df null', ft8Liste(z, 0)[0].df === null);
pruefe('leer bleibt leer', ft8Liste([], 14074000).length === 0 && ft8Liste(null, 1).length === 0);
// 2026-11-30: nach einem Bandwechsel standen die Funde vom alten Band mit
// Abstaenden wie „+10424412 Hz" in der Liste. Nur was im Tonfenster liegt.
const nachWechsel = ft8Liste(z, 3573000);
pruefe('Funde vom anderen Band fallen heraus', nachWechsel.length === 0, nachWechsel.map((x) => x.ruf + ' ' + x.df).join(' '));
pruefe('am Fensterrand +4900 Hz bleibt drin', ft8Liste([spotLesen('9,14078900,K1ABC,FT8,LONGPATH,3'.split(','))], 14074000).length === 1);
// Feld 12 (2026-12-05): DT des eigenen Funds, leer = nicht gemessen.
{
  const mitDt = ft8Liste([spotLesen('0,14074500,K1ABC,FT8,LONGPATH,3,#00b4d8,-7,FT8  CQ K1ABC FN42,Longpath,0,-0.4'.split(','))], 14074000);
  pruefe('DT kommt mit', mitDt.length === 1 && mitDt[0].dt === -0.4, JSON.stringify(mitDt[0]));
  const ohneDt = ft8Liste([spotLesen('0,14074500,K1ABC,FT8,LONGPATH,3,#00b4d8,-7,FT8  CQ K1ABC FN42,Longpath,0,'.split(','))], 14074000);
  pruefe('leeres DT bleibt null, keine erfundene 0', ohneDt[0].dt === null);
  pruefe('aelteres Longpath ohne Feld 12: null', l[0].dt === null);
}
pruefe('Alter in s', alterText(12) === '12 s');
pruefe('Alter in min', alterText(130) === '2 min');

// Felder 13/14 (2026-12-08): neues Grid und Sendeton.
{
  const m = '9,14075230,JA1QRS,FT8,LONGPATH,3,,-12,FT8  CQ JA1QRS PM95,,0,0.2,1,1230'.split(',');
  const s14 = spotLesen(m);
  pruefe('Feld 13 neues Grid', s14.neuesGrid === true);
  pruefe('Feld 14 Sendeton', s14.sendeTon === 1230);
  const alt = spotLesen('0,14074350,EA1AAA,FT8,LONGPATH,40'.split(','));
  pruefe('aeltere Fassung: kein Grid, kein Sendeton', alt.neuesGrid === false && alt.sendeTon === null);
  const l2 = ft8Liste([s14], 14074000);
  pruefe('Feld 15 Land', spotLesen([...m, 'Japan']).land === 'Japan' && s14.land === '');
  pruefe('ft8Liste reicht beides durch', l2[0].neuesGrid === true && l2[0].sendeTon === 1230 && l2[0].df === 1230);
}

console.log(fehler ? `\n${fehler} FEHLT` : '\nalles ok');
process.exit(fehler ? 1 : 0);
