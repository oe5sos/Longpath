// Spots im Bild — die reinen Teile.
//
// Kein DOM, kein WebSocket, kein Canvas. Was hier steht, ist die Rechnerei,
// die auf einem Telefon still falsch sein kann:
//
//   1. **Die Stelle.** Ein Spot sitzt auf einer Frequenz, das Bild zeigt eine
//      Spanne. Rechnet man die Stelle anders aus als den Abstimmstrich, sitzt
//      die Marke ein paar Pixel daneben — und wer sie antippt, landet neben
//      der Station. Darum dieselbe Rechnung wie `frequenzAnStelle()`, nur
//      andersherum.
//
//   2. **Die Beschriftungen.** Zwei Spots 300 Hz auseinander sind auf einem
//      Telefon derselbe Pixel. Uebereinandergedruckte Rufzeichen sind nicht
//      nur haesslich, sie sind unlesbar — und eine unlesbare Marke ist
//      schlimmer als keine, weil man sie trotzdem antippt.
//
//   3. **Das Alter.** Ein Spot von vor zwanzig Minuten ist meistens weg.
//      Er darf stehen, aber nicht so hell wie einer von vor einer Minute.
//
// Gegenstueck in Longpath: `SpotAuswahl` und der Befehl `spots:` in
// TciServer.cpp.

/** `spot_zeile:`-Argumente -> Satz. Gibt `null`, wenn nichts dasteht. */
export function spotLesen(args) {
  const nr = parseInt(args[0], 10);
  const hz = parseInt(args[1], 10);
  const ruf = (args[2] || '').trim().toUpperCase();
  if (isNaN(nr) || isNaN(hz) || hz <= 0 || !ruf) return null;
  const alter = parseInt(args[5], 10);
  // Siebtes Feld (2026-12-04): die Farbe, in der Longpath den Spot im
  // Panadapter zeichnet (Override -> DXCC -> Quelle -> Cyan). Aeltere
  // Longpath-Fassungen schicken es nicht; dann bleibt `farbe` null.
  const f = (args[6] || '').trim();
  // Felder 8 und 9 (2026-12-05): dB (leer = nicht gemessen) und Kommentar;
  // bei einem eigenen Fund "FT8 <Nachricht>".
  const db = parseInt(args[7], 10);
  // Feld 12 (2026-12-05): DT des eigenen FT8-Funds; leer = nicht gemessen.
  const dtT = (args[11] || '').trim();
  const dt = dtT === '' ? NaN : parseFloat(dtT);
  return {
    dt: isNaN(dt) ? null : dt,
    farbe: /^#[0-9a-f]{6}$/i.test(f) ? f.toLowerCase() : null,
    snr: isNaN(db) ? null : db,
    kommentar: (args[8] || '').trim(),
    spotter: (args[9] || '').trim(),        // Feld 10, seit 2026-12-05
    anMich: (args[10] || '').trim() === '1', // Feld 11: Longpath entscheidet
    // Felder 13 und 14 (2026-12-08): neues Grid (Longpath prueft gegen das
    // Logbuch) und der eigene Sendeton (Ft8/SendeTonHz). Aeltere Fassungen
    // schicken sie nicht: neuesGrid false, sendeTon null.
    neuesGrid: (args[12] || '').trim() === '1',
    sendeTon: (() => { const t = parseInt(args[13], 10); return isNaN(t) ? null : t; })(),
    // Feld 15 (2026-12-08): Land des Absenders (cty.dat, Ft8Applet::landFuer).
    land: (args[14] || '').trim(),
    nr, hz, ruf,
    mode:   (args[3] || '').trim().toUpperCase(),
    quelle: (args[4] || '').trim().toUpperCase(),
    alterSek: isNaN(alter) ? 0 : Math.max(0, alter),
  };
}

/** Ab hier gilt ein Spot als alt und wird blasser; bei kVerblasstAb ist er
 *  so blass wie er wird. Er verschwindet NICHT — das entscheidet Longpath
 *  anhand der Lebenszeit, und zwei Stellen, die ueber dasselbe befinden,
 *  laufen auseinander. */
export const kFrischBis   = 120;    // s
export const kVerblasstAb = 1800;   // s
export const kMindestDeckung = 0.3;

/** 1.0 frisch, kMindestDeckung ab kVerblasstAb, dazwischen linear. */
export function deckung(alterSek) {
  const a = Math.max(0, alterSek || 0);
  if (a <= kFrischBis) return 1;
  if (a >= kVerblasstAb) return kMindestDeckung;
  const t = (a - kFrischBis) / (kVerblasstAb - kFrischBis);
  return 1 - t * (1 - kMindestDeckung);
}

/**
 * Marken fuer das Bild.
 *
 * `mitteHz` ist die abgestimmte Frequenz (= Bildmitte, Longpath fuehrt sie
 * nach), `spanneHz` die gezeigte Breite, `breitePx` die Breite des Bildes.
 *
 * `beschriftungPx` ist die geschaetzte Breite eines Rufzeichens. Marken,
 * deren Beschriftungen sich ueberschneiden wuerden, kommen in die naechste
 * Reihe — nicht uebereinander. Zwei Spots 300 Hz auseinander sind auf einem
 * Telefon derselbe Pixel, und das ist nicht der Ausnahmefall: ein Pile-up
 * sieht genau so aus.
 *
 * Gibt `{x, hz, ruf, mode, quelle, reihe, deckung}` zurueck, nach x sortiert.
 * Was ausserhalb des Bildes laege, faellt weg.
 */
export function marken(zeilen, mitteHz, spanneHz, breitePx,
                       { beschriftungPx = 54, reihen = 3 } = {}) {
  const aus = [];
  if (!Array.isArray(zeilen) || !(spanneHz > 0) || !(breitePx > 0)) return aus;

  for (const z of zeilen) {
    if (!z || !(z.hz > 0)) continue;
    // Dieselbe Rechnung wie frequenzAnStelle(), nur andersherum.
    const anteil = (z.hz - mitteHz) / spanneHz + 0.5;
    if (anteil < 0 || anteil > 1) continue;
    aus.push({
      x: anteil * breitePx,
      hz: z.hz, ruf: z.ruf, mode: z.mode, quelle: z.quelle,
      farbe: z.farbe || null,
      kommentar: z.kommentar || '', spotter: z.spotter || '',
      alterSek: z.alterSek || 0,
      deckung: deckung(z.alterSek),
      reihe: 0,
    });
  }

  aus.sort((a, b) => a.x - b.x);

  // Reihen vergeben: je Reihe merken, wo die letzte Beschriftung endet.
  // Passt eine Marke in keine Reihe, bleibt sie in der letzten — lieber
  // eine enge Stelle als eine Marke, die es nicht gibt.
  const endet = new Array(reihen).fill(-Infinity);
  for (const m of aus) {
    const anfang = m.x - beschriftungPx / 2;
    let r = 0;
    while (r < reihen && anfang < endet[r]) r++;
    // Kein Platz in den Reihen: `uebrig` -- das Bild sammelt solche Marken
    // wie am Mac in ein "+N"-Abzeichen, statt Schrift auf Schrift zu legen
    // (2026-12-03, am Handy lagen DL1BBB, S57CCC und G4LMN uebereinander).
    m.uebrig = r >= reihen;
    m.reihe = Math.min(r, reihen - 1);
    if (!m.uebrig) endet[m.reihe] = m.x + beschriftungPx / 2;
  }
  return aus;
}

/**
 * Die Marke, deren BESCHRIFTUNG unter dem Finger liegt — oder `null`.
 *
 * Getrennt von `trefferBei`, und das ist der ganze Punkt: auf dem
 * Rufzeichen steht das Rufzeichen (QRZ, ins Logblatt), auf dem Strich steht
 * die Frequenz (abstimmen). Wer beides auf denselben Tipp legt, muss sich
 * für eines entscheiden und nimmt dem Bediener das andere weg.
 *
 * Geprüft wird gegen den Kasten, den das Zeichnen WIRKLICH gesetzt hat
 * (`m.kasten`), nicht gegen eine zweite Rechnung. Zwei Rechnungen laufen
 * auseinander, und dann trifft der Finger etwas anderes als das Auge sieht.
 * Marken ohne Kasten (noch nie gezeichnet) zählen nicht.
 */
export function trefferAufSchrift(marken, x, y, luft = 4) {
  for (const m of marken || []) {
    const k = m && m.kasten;
    if (!k) continue;
    if (x >= k.x - luft && x <= k.x + k.b + luft
        && y >= k.y - luft && y <= k.y + k.h + luft) {
      return m;
    }
  }
  return null;
}

/**
 * Die Marke unter dem Finger, oder `null`.
 *
 * `radiusPx` ist grosszuegig: ein Finger ist breiter als ein Strich. Bei
 * zwei Treffern gewinnt der naehere — und bei gleichem Abstand der ERSTE,
 * damit zweimal Tippen nicht zweimal etwas anderes trifft.
 */
export function trefferBei(marken, x, radiusPx = 22) {
  let beste = null, bester = Infinity;
  for (const m of marken || []) {
    const d = Math.abs(m.x - x);
    if (d <= radiusPx && d < bester) { beste = m; bester = d; }
  }
  return beste;
}

// ── FT8-Liste (2026-11-26) ────────────────────────────────────────────────
//
// Longpaths eigener Dekoder legt jeden Fund als Spot ab (Ft8Applet ->
// RadioModel::onNativeFt8Decode, Quelle „Longpath", Modus aus dem Kommentar,
// 120 s Lebenszeit). Die App bekommt sie mit derselben `spots:`-Abfrage wie
// Cluster und RBN. Hier wird daraus die Liste: nur die eigenen Funde (nicht
// ein FT8-Spot aus dem Cluster -- das hat jemand anderes gehoert), je
// Rufzeichen der frischeste, neueste oben.
export const FT8_MODI = ['FT8', 'FT4', 'FT2'];
export const FT8_QUELLE = 'LONGPATH';

/** -> [{ruf, hz, df, mode, alterSek}], neueste zuerst, bei Gleichstand nach
 *  Abstand zur Dial-Frequenz. `dialHz` ist die abgestimmte Frequenz; ohne
 *  sie bleibt df null (die Zeile wird trotzdem gezeigt). */
export function ft8Liste(zeilen, dialHz) {
  if (!Array.isArray(zeilen)) return [];
  const je = new Map();
  for (const z of zeilen) {
    if (!z || !z.ruf || z.quelle !== FT8_QUELLE || !FT8_MODI.includes(z.mode)) continue;
    // Nur was im Tonfenster um die Skala liegt (2026-11-30): nach einem
    // Bandwechsel standen sonst die Funde vom alten Band mit Abstaenden wie
    // „+10424412 Hz" in der Liste. FT8/FT4 liegen 0..4000 Hz ueber der Skala.
    if (dialHz > 0 && (z.hz - dialHz < -500 || z.hz - dialHz > 5000)) continue;
    const alt = je.get(z.ruf);
    if (alt && alt.alterSek <= z.alterSek) continue;
    // Die Nachricht ohne die vorangestellte Betriebsart ("FT8 CQ JA1QRS
    // PM95" -> "CQ JA1QRS PM95"), wie das Ft8Applet sie zeigt.
    const k = (z.kommentar || '').replace(/\s+/g, ' ').trim();
    const nachricht = k.toUpperCase().startsWith(z.mode + ' ') ? k.slice(z.mode.length + 1) : k;
    je.set(z.ruf, {
      snr: z.snr ?? null, dt: z.dt ?? null, nachricht, farbe: z.farbe || null, anMich: !!z.anMich,
      neuesGrid: !!z.neuesGrid, sendeTon: z.sendeTon ?? null, land: z.land || '',
      ruf: z.ruf, hz: z.hz, mode: z.mode, alterSek: z.alterSek || 0,
      df: dialHz > 0 ? z.hz - dialHz : null,
    });
  }
  return [...je.values()].sort((a, b) =>
    (a.alterSek - b.alterSek)
    || (Math.abs(a.df ?? 0) - Math.abs(b.df ?? 0))
    || a.ruf.localeCompare(b.ruf));
}

/** „12 s", „3 min" -- mehr braucht eine Liste mit 120 s Lebenszeit nicht. */
export function alterText(sek) {
  const s = Math.max(0, Math.round(sek || 0));
  return s < 90 ? s + ' s' : Math.round(s / 60) + ' min';
}
