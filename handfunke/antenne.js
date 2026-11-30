// Die Antenne von der Seite aus — die reinen Teile (2026-11-29).
//
// Kein DOM, kein WebSocket. Longpath meldet (TciServer.cpp, Antennenblock):
//
//   antenna_list:<rx1|rx2|..>,<tx1|tx2|..>;   die Antennen des GERÄTS
//   antenna_ist:<trx>,<rx>,<tx>;              was gerade geschaltet ist
//   antenna_ok:<rx|tx>,<trx>,<name>;          angenommen
//   antenna_err:<trx>,<grund>;                abgelehnt, mit Grund
//
// Was hier still falsch sein kann:
//
//   1. **Eine Antenne, die es nicht gibt.** Die Flex hat kein ANT3; eine
//      Seite, die ANT1..ANT4 fest anbietet, schickt einen Befehl, den
//      Longpath ablehnt — oder schlimmer, ein Gerät schaltet still eine
//      andere. Angeboten wird darum NUR, was `antenna_list:` nennt.
//   2. **Ein altes Longpath.** Es kennt den Befehl nicht und schweigt.
//      Das ist kein Fehler des Bedieners; es gibt einen leisen Hinweis,
//      keine Warnung.
//   3. **Senden.** Die Sendeantenne schaltet Longpath beim Senden nicht um.
//      Die Seite zeigt das, statt einen Knopf anzubieten, der nichts tut.

/** `antenna_list:`-Argumente -> { rx: [...], tx: [...] }. */
export function listeLesen(args) {
  const teile = (s) => (s || '').split('|').map((n) => n.trim()).filter(Boolean);
  return { rx: teile(args[0]), tx: teile(args[1]) };
}

/** `antenna_ist:`-Argumente -> { trx, rx, tx } oder null. */
export function istLesen(args) {
  const trx = parseInt(args[0], 10);
  if (isNaN(trx)) { return null; }
  return { trx, rx: (args[1] || '').trim(), tx: (args[2] || '').trim() };
}

/** Was auf der Pille steht. Gleich: eine Antenne; verschieden: beide. */
export function pillenText(stand) {
  if (!stand || (!stand.rx && !stand.tx)) { return { rx: '—', tx: '' }; }
  if (stand.rx === stand.tx) { return { rx: stand.rx, tx: '' }; }
  return { rx: stand.rx || '—', tx: stand.tx || '—' };
}

/**
 * Was bei einer Ablehnung unter der Auswahl steht. Kein Rot: Rot bleibt
 * der Warnung, und eine abgelehnte Antenne ist keine.
 */
export function fehlerText(roh) {
  const t = (roh || '').trim();
  if (/senden laeuft/i.test(t)) { return 'Beim Senden schaltet die Sendeantenne nicht um.'; }
  if (/unbekannte antenne/i.test(t)) { return 'Diese Antenne hat das Gerät nicht.'; }
  if (/keine umschaltung/i.test(t)) { return 'Dieses Gerät meldet keine Antennenwahl.'; }
  if (/kein empfaenger/i.test(t)) { return 'Kein Empfänger.'; }
  return t ? `Nicht umgeschaltet: ${t}` : 'Nicht umgeschaltet.';
}

/** Der leise Hinweis, wenn Longpath den Befehl nicht kennt. */
export const ALT_HINWEIS = 'Antennenwahl braucht ein neueres Longpath';

/**
 * Wie lange nach `ready` auf `antenna_list:` gewartet wird, bevor der
 * Hinweis kommt. Longpath antwortet in Millisekunden; drei Sekunden
 * decken auch eine zähe Fernleitung.
 */
export const WARTE_MS = 3000;
