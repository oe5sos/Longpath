#!/usr/bin/env node
// Pruefstand fuer die Antennenwahl auf der Seite (2026-11-29).
//
// Zwei Fehler sind hier moeglich, und beide sieht man erst am Geraet:
//
//   * Die Seite bietet eine Antenne an, die es nicht gibt (ANT3 an der
//     Flex). Angeboten wird nur, was `antenna_list:` nennt -- also muss
//     das Lesen der Liste stimmen, auch bei leerer TX-Liste.
//   * Eine Ablehnung liest sich wie ein Defekt. „senden laeuft" muss als
//     Grund ankommen, nicht als „Fehler".
//
//     node pruefe-antenne.mjs

import { listeLesen, istLesen, pillenText, fehlerText, ALT_HINWEIS, WARTE_MS } from './antenne.js';

let fehler = 0;
const pruefe = (name, ok, text = '') => {
  if (ok) { console.log(`  ok    ${name}`); }
  else { console.log(`  FEHLT ${name}${text ? ': ' + text : ''}`); fehler++; }
};

console.log('Liste lesen\n');
{
  // So kommt die Zeile von der Flex (tci.js teilt an Kommas).
  const l = listeLesen(['ANT1|ANT2|RX_A|RX_B|XVTA|XVTB', 'ANT1|ANT2|XVTA|XVTB']);
  pruefe('RX-Liste vollstaendig, in der Reihenfolge des Geraets',
         l.rx.join(',') === 'ANT1,ANT2,RX_A,RX_B,XVTA,XVTB', l.rx.join(','));
  pruefe('TX-Liste ohne die reinen Empfangsbuchsen',
         l.tx.join(',') === 'ANT1,ANT2,XVTA,XVTB' && !l.tx.includes('RX_A'));
  pruefe('kein ANT3, wo das Geraet keins hat', !l.rx.includes('ANT3'));
  const leer = listeLesen(['', '']);
  pruefe('leere Liste ist leer, nicht [""]', leer.rx.length === 0 && leer.tx.length === 0);
  pruefe('fehlende TX-Haelfte ist leer', listeLesen(['ANT1']).tx.length === 0);
  pruefe('Raender werden eingefangen', listeLesen([' ANT1 | ANT2 ', '']).rx.join(',') === 'ANT1,ANT2');
}

console.log('\nStand lesen');
{
  const s = istLesen(['0', 'RX_A', 'ANT2']);
  pruefe('Empfaenger, RX und TX kommen an', s.trx === 0 && s.rx === 'RX_A' && s.tx === 'ANT2');
  pruefe('ohne Empfaenger -> null', istLesen(['', 'ANT1', 'ANT1']) === null);
  pruefe('Unfug -> null', istLesen(['x']) === null);
}

console.log('\nWas auf der Pille steht');
{
  const gleich = pillenText({ rx: 'ANT1', tx: 'ANT1' });
  pruefe('gleich -> eine Antenne', gleich.rx === 'ANT1' && gleich.tx === '');
  const versch = pillenText({ rx: 'RX_A', tx: 'ANT2' });
  pruefe('verschieden -> beide', versch.rx === 'RX_A' && versch.tx === 'ANT2');
  pruefe('nichts bekannt -> Strich, keine erfundene ANT1', pillenText(null).rx === '—');
}

console.log('\nAblehnung');
{
  pruefe('beim Senden: sagt warum', /Senden/.test(fehlerText('senden laeuft')));
  pruefe('unbekannte Antenne: sagt es', /hat das Gerät nicht/.test(fehlerText('unbekannte antenne ANT3')));
  pruefe('keine Umschaltung: sagt es', /keine Antennenwahl/.test(fehlerText('keine umschaltung')));
  pruefe('ein unbekannter Grund wird gesagt, nicht verschluckt',
         /etwas neues/.test(fehlerText('etwas neues')));
  pruefe('ohne Grund kein leerer Text', fehlerText('').length > 0);
}

console.log('\nAltes Longpath');
{
  pruefe('der Hinweis nennt Longpath, nicht einen Fehler',
         /Longpath/.test(ALT_HINWEIS) && !/fehler/i.test(ALT_HINWEIS));
  pruefe('gewartet wird mindestens eine Sekunde', WARTE_MS >= 1000);
}

console.log(fehler ? `\n${fehler} FEHLT` : '\nalles ok');
process.exit(fehler ? 1 : 0);
