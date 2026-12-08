// Den Rotor von der Seite aus — die reinen Teile.
//
// Kein DOM, kein WebSocket. Hier steht, was auf einem Telefon still falsch
// sein kann, wenn am anderen Ende ein Mast steht:
//
//   1. **Die Peilung unter dem Finger.** Eine Scheibe, auf die man tippt,
//      rechnet einen Winkel aus. Rechnet sie falsch herum oder mit dem
//      falschen Nullpunkt, dreht die Antenne woanders hin als dorthin, wo
//      der Finger war — und das merkt man erst, wenn nichts mehr zu hören
//      ist.
//
//   2. **Der versehentliche Griff.** Ein Tipp, der sofort dreht, ist auf
//      einem Telefon in der Hosentasche eine schlechte Idee. Darum wählt
//      der erste Tipp nur, und erst ein zweiter, bewusster Griff dreht —
//      dieselbe Entscheidung wie bei der Sendetaste (Entwurf 1,
//      2026-10-04).
//
//   3. **Die alte Stellung.** Ein Rotor ist langsame Mechanik am Ende eines
//      Drahtes. Eine Nadel, die eine veraltete Richtung zeigt, ohne das zu
//      sagen, ist schlimmer als eine, die nichts zeigt — so steht es schon
//      im Kopf von RotorController.h, und die Seite hält sich daran.

/** `rotor_ist:`-Argumente -> Stand. Gibt `null`, wenn nichts dasteht. */
export function standLesen(args) {
  const grad = parseFloat(args[0]);
  if (isNaN(grad)) return null;
  // Der Zustand kommt als NAME, nicht als Zahl. Vorher stand hier eine
  // Nummer aus RotorController::State, und damit kannten zwei Stellen
  // dieselbe Zaehlung: die Aufzaehlung im Programm und diese Datei. Wer
  // einen Zustand in die Mitte einfuegt, verschiebt alles darueber -- und
  // dann stand unter der Scheibe "DREHT", wenn der Rotor einen Fehler
  // meldet. Am anderen Ende haengt ein Mast.
  const zustand = (args[1] || '').trim().toLowerCase();
  return {
    grad: ((grad % 360) + 360) % 360,
    zustand: zustand || GETRENNT,
    frisch: (args[2] || '') === '1',
    // Feld 4 (Runde 154): RotorController::description(); alte Longpaths
    // schicken es nicht.
    name: String(args[3] || '').trim(),
    // Feld 5: die letzte Fehlermeldung (errorOccurred), leer ohne Fehler.
    fehler: String(args[4] || '').trim(),
  };
}

/**
 * Die Statuszeile des Rotor/Log-Panels bei einem Zustandswechsel, wie
 * RotorLogbookPanel an RotorController::stateChanged (setStatus):
 * bereit -> "Rotator connected — %1", verbindet -> "Connecting to %1…",
 * getrennt -> "Rotator disconnected" (Warnung). „dreht" setzt am Mac nichts;
 * eine neue Meldung in Feld 5 wird "Rotator: %1" wie errorOccurred.
 * Gibt null, wenn sich nichts zu sagen aendert.
 */
export function statusZeile(alt, neu) {
  if (!neu) { return null; }
  // Eine NEUE Fehlermeldung wie errorOccurred -> "Rotator: %1". Beim ersten
  // Stand nicht: eine alte Meldung von vorhin waere keine Nachricht.
  if (alt && neu.fehler && neu.fehler !== alt.fehler) {
    return { text: `Rotator: ${neu.fehler}`, warn: true };
  }
  if (alt && alt.zustand === neu.zustand) { return null; }
  const n = neu.name || 'rotator';
  switch (neu.zustand) {
    case BEREIT:    return { text: neu.name ? `Rotator connected — ${neu.name}` : 'Rotator connected', warn: false };
    case VERBINDET: return { text: `Connecting to ${n}…`, warn: false };
    case GETRENNT:  return { text: 'Rotator disconnected', warn: true };
    default:        return null;
  }
}

/** Zustandsnamen aus `rotor_ist:` (TciServer.cpp, Rotorblock). */
export const GETRENNT = 'getrennt', VERBINDET = 'verbindet',
             BEREIT = 'bereit', DREHT = 'dreht', FEHLER = 'fehler';

/** Was unter der Scheibe steht. Kein Rot: Rot bleibt der Warnung. */
export function zustandText(stand) {
  if (!stand) return 'KEIN ROTOR';
  switch (stand.zustand) {
    case GETRENNT:  return 'NICHT VERBUNDEN';
    case VERBINDET: return 'VERBINDET …';
    case DREHT:     return 'DREHT …';
    case FEHLER:    return 'ROTOR MELDET EINEN FEHLER';
    case BEREIT:    return stand.frisch ? '' : 'STELLUNG VON VORHIN';
    // Ein Name, den diese Seite nicht kennt, wird GESAGT und nicht
    // verschluckt. Vorher fiel jeder unbekannte Zustand in denselben Zweig
    // wie "bereit" und zeigte bei frischer Stellung gar nichts -- also las
    // sich ein unbekannter Zustand wie "alles in Ordnung".
    default:        return 'ZUSTAND UNBEKANNT';
  }
}

/**
 * Was bei einer Ablehnung unter der Scheibe steht.
 *
 * „nicht freigegeben" ist richtig und reicht nicht: auf einem Telefon
 * steht man damit vor einer Scheibe, die sich nicht dreht, und weiss
 * nicht, ob der Rotor kaputt ist, das Netz weg ist oder ein Schalter
 * fehlt. Am 2026-10-01 stand der Betreiber eine Stunde vor einer Seite,
 * die nur „keine Antwort" meldete, waehrend Longpath jede Verbindung
 * still abwies — dieselbe Sorte Auskunft, derselbe verlorene Abend.
 *
 * Seit dem 2026-10-07 gilt eine Verbindung ueber die Bruecke als aus dem
 * Netz, also trifft genau diese Ablehnung jeden, der vom Telefon drehen
 * will, bis der Schalter steht. Dann soll dort stehen, WO er steht.
 */
export function fehlerText(roh) {
  const t = (roh || '').trim();
  if (/nicht freigegeben/i.test(t)) {
    return 'NICHT FREIGEGEBEN \u2014 Setup \u203A CAT & Network \u203A TCI Server';
  }
  if (/peilung unbrauchbar/i.test(t)) {
    // Kommt nur bei einer Zahl, die keine ist. Der Bediener kann hier
    // nichts richten, aber er soll sehen, dass es an der Zahl lag und
    // nicht am Mast.
    return 'PEILUNG UNBRAUCHBAR';
  }
  if (/ausserhalb des drehbereichs/i.test(t)) {
    // Der eingestellte Drehbereich (Rotor-Fenster am Mac) schliesst das Ziel
    // aus -- an der Station der Osten hinter dem Berg.
    return 'AUSSERHALB DES DREHBEREICHS \u2014 nicht gedreht';
  }
  return t ? t.toUpperCase() : 'ABGELEHNT';
}

/**
 * Welche Peilung liegt unter dem Finger?
 *
 * `x`/`y` sind relativ zur Mitte der Scheibe, in Bildpunkten, mit y nach
 * UNTEN (so wie jede Bildschirmkoordinate). Null Grad ist oben (Nord), und
 * gezählt wird im Uhrzeigersinn — wie auf jedem Kompass.
 *
 * Gibt `null` zurück, wenn der Finger zu nah an der Mitte war: dort ist die
 * Richtung nicht bestimmbar, und ein Tipp auf den Mittelpunkt darf keine
 * willkürliche Peilung ergeben.
 */
export function peilungAus(x, y, mindestRadius = 12) {
  const r = Math.sqrt(x * x + y * y);
  if (!(r >= mindestRadius)) return null;
  // atan2(x, -y): Nord oben, im Uhrzeigersinn. Nicht atan2(y, x) --
  // das waere Ost = 0 und gegen den Uhrzeigersinn.
  let g = Math.atan2(x, -y) * 180 / Math.PI;
  if (g < 0) g += 360;
  // Auf ganze Grad: feiner kann ein Finger nicht zielen, und ein Rotor
  // auch nicht.
  g = Math.round(g) % 360;
  return g;
}

/**
 * Die Sicherung: erst wählen, dann drehen.
 *
 * `waehle(grad)` merkt sich ein Ziel. `bestaetige()` gibt es frei — aber
 * nur, wenn vorher wirklich gewählt wurde und die Wahl nicht zu alt ist.
 * Eine Wahl, die eine Minute alt ist, gehört dem Finger von vorhin.
 */
export class Sicherung {
  constructor({ haltbarMs = 15000 } = {}) {
    this.haltbarMs = haltbarMs;
    this.ziel = null;
    this.gewaehltBei = 0;
  }

  waehle(grad, jetztMs) {
    if (typeof grad !== 'number' || !isFinite(grad) || grad < 0 || grad >= 360) {
      return false;
    }
    this.ziel = grad;
    this.gewaehltBei = jetztMs;
    return true;
  }

  /** Noch gültig? */
  gilt(jetztMs) {
    return this.ziel !== null && (jetztMs - this.gewaehltBei) <= this.haltbarMs;
  }

  /**
   * Gibt das Ziel frei und vergisst es — oder `null`, wenn nichts gewählt
   * war oder die Wahl zu alt ist. Danach ist die Sicherung wieder zu: ein
   * zweiter Druck dreht nicht noch einmal.
   */
  bestaetige(jetztMs) {
    if (!this.gilt(jetztMs)) { this.verwerfen(); return null; }
    const z = this.ziel;
    this.verwerfen();
    return z;
  }

  verwerfen() { this.ziel = null; this.gewaehltBei = 0; }
}

/**
 * `rotor_peilung:`-Argumente -> {ruf, grad, km, land, lang, kurzFrei, langFrei}
 * oder null.
 *
 *   rotor_peilung:<ruf>,<kurz>,<km>,<land>,<lang>,<kurzFrei>,<langFrei>,<quelle>;
 *
 * `<quelle>` (seit 2026-11-27): `land` = Mitte des Landes (grob), `locator` =
 * genau der eingegebene Locator. Aeltere Longpath-Fassungen senden es nicht;
 * dann ist es leer und gilt wie `land`.
 *
 * Die Peilung kommt aus Longpath (cty.dat, Mitte des Landes, vom eigenen
 * Locator aus) -- dieselbe Zahl, die das Rotor-Feld am Mac zuerst zeigt.
 * `kurzFrei`/`langFrei` sagen, ob der eingestellte Drehbereich den Weg
 * erlaubt (RotorController::zielErlaubt); ohne Rotor beide false.
 */
export function peilungLesen(args) {
  const a = args || [];
  const ruf = (a[0] || '').trim().toUpperCase();
  const grad = parseFloat(a[1]);
  const km = parseInt(a[2], 10);
  if (!ruf || !isFinite(grad) || grad < 0 || grad > 360) return null;
  const kurz = Math.round(grad) % 360;
  const langRoh = parseFloat(a[4]);
  const lang = isFinite(langRoh) ? Math.round(langRoh) % 360 : (kurz + 180) % 360;
  return { ruf, grad: kurz, km: isNaN(km) ? null : km, land: (a[3] || '').trim(),
           lang, kurzFrei: (a[5] || '').trim() === '1', langFrei: (a[6] || '').trim() === '1',
           quelle: (a[7] || '').trim().toLowerCase() === 'locator' ? 'locator' : 'land' };
}

/**
 * Was jemand ins Rotorfeld tippt -> was an `rotor_peilung:` geht, oder ''.
 * Grossbuchstaben, ohne Leerzeichen; nur Buchstaben, Ziffern und `/`
 * (Portabel-Zusaetze). Komma und Semikolon wuerden die TCI-Zeile zerlegen.
 */
export function rufEingabe(text) {
  const t = String(text || '').toUpperCase().replace(/\s+/g, '');
  if (!/^[A-Z0-9/]{2,12}$/.test(t)) return '';
  return t;
}

/** Locator (4 oder 6 Zeichen) wie Longpaths isValidGridSquare. */
export function istLocator(text) {
  return /^[A-R]{2}[0-9]{2}([A-X]{2})?$/.test(String(text || '').toUpperCase());
}

// ── Rechtsklick auf die Rose (Runde 151) ─────────────────────────────────
// Wie RotorLogbookPanel::buildAimMenu: Peilen ▸ acht Himmelsrichtungen, die
// vier gelernten Ziele, Park, Gegenkurs, Rotor-Einstellungen. Die Ziele kommen
// aus Longpath (rotor_ziele_ist:<name1>,<grad1>,...,<name4>,<grad4>,<park>);
// gelernt wird am Mac -- „Lernen, umbenennen…" steht hier gesperrt.

/** rotor_ziele_ist-Felder -> {ziele:[{name, grad}] x4, park}; grad null = leer. */
export function zieleLesen(args) {
  const zahl = (s) => {
    const t = String(s === undefined ? '' : s).trim();
    const n = Number(t);
    return t !== '' && Number.isFinite(n) ? n : null;
  };
  const ziele = [];
  for (let i = 0; i < 4; i += 1) {
    ziele.push({ name: String(args[i * 2] || '').trim(), grad: zahl(args[i * 2 + 1]) });
  }
  return { ziele, park: zahl(args[8]) };
}

const kRichtungen = [['N', 0], ['NE', 45], ['E', 90], ['SE', 135],
  ['S', 180], ['SW', 225], ['W', 270], ['NW', 315]];

/**
 * Die Eintraege des Menues. `grad` heisst: Ziel auf diese Peilung setzen.
 * `ziel` ist das aktuelle Rosenziel (null = keins) -- davon haengt der
 * Gegenkurs ab, wie lp->setEnabled(m_dial->hasTarget()).
 */
export function zielMenue(daten, ziel) {
  const d = daten || zieleLesen([]);
  const zahlText = (g) => String(Math.round(g * 100) / 100);
  const m = [];
  m.push({ t: 'Peilen', unter: kRichtungen.map(([n, g]) => ({ t: `${n} · ${g}°`, grad: g })) });
  m.push('-');
  d.ziele.forEach((z, i) => {
    const t = z.name ? `${z.name} · ${z.grad === null ? '—' : zahlText(z.grad)}°` : `Ziel ${i + 1} (leer)`;
    m.push({ t, unter: [
      { t: 'Hierhin zielen', grad: z.grad, aus: z.grad === null },
      { t: 'Lernen, umbenennen…', aus: true, tip: 'Am Mac im Rotor/Log-Panel' },
    ] });
  });
  m.push('-');
  m.push({ t: d.park === null ? 'Park (nicht gelernt)' : `Park · ${zahlText(d.park)}°`, unter: [
    { t: 'Park anzielen', grad: d.park, aus: d.park === null },
    { t: 'Park lernen…', aus: true, tip: 'Am Mac im Rotor/Log-Panel' },
  ] });
  const hat = ziel !== null && ziel !== undefined && Number.isFinite(Number(ziel));
  m.push({ t: 'Gegenkurs (±180°)', aus: !hat, grad: hat ? (Number(ziel) + 180) % 360 : null,
    tip: 'Dreht die PEILUNG auf den langen Weg. Erst zielen, dann Gegenkurs, dann Rotate.' });
  m.push('-');
  m.push({ t: 'Rotor-Einstellungen…', aus: true, tip: 'Am Mac' });
  return m;
}
