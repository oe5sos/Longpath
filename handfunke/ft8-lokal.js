// FT8/FT4 in der App selbst dekodieren (2026-12-07).
//
// Longpath dekodiert FT8 nativ (Ft8Stream + Ft8Decoder, ft8_lib). Haengt die
// App an der Flex-Bruecke, kommt keine FT8-Liste: die Bruecke dekodiert
// nichts. Hier dasselbe im Browser: der Empfangston (12 kHz, wie er fuer den
// Lautsprecher ohnehin ankommt) wird an den UTC-Takt angelegt, nach jedem
// Fenster in einem Worker mit dem JS-Port von ft8_lib (ft8-dekoder.js)
// dekodiert, und die Funde werden zu Zeilen in derselben Form wie Longpaths
// spot_zeile:, damit die FT8-Liste sie ohne zweiten Weg zeigt.
//
// Fensterlaengen wie ft8_lib: FT8 15 s, FT4 7,5 s, FT2 3,75 s.

export const FENSTER_S = { FT8: 15, FT4: 7.5, FT2: 3.75 };
const RATE = 12000;
const PUFFER_S = 40;              // so viel Ton halten wir vor
const NACHLAUF_MS = 400;          // nach der Fenstergrenze warten (Netzlaufzeit)
const LEBEN_S = 120;              // wie lange ein Fund in der Liste bleibt

/** Steht mein Rufzeichen als Wort in der Nachricht (auch in <...>)? Dieselbe
 *  Regel wie Longpaths TciServer fuer spot_zeile Feld 11 („an mich"). */
export function anMich(text, meinRuf) {
  const ich = String(meinRuf || '').trim().toUpperCase();
  if (!ich) { return false; }
  return String(text || '').toUpperCase().split(' ').filter(Boolean).some((w) => {
    if (w.length >= 3 && w.startsWith('<') && w.endsWith('>')) { w = w.slice(1, -1); }
    return w === ich;
  });
}

/** Wer sendet? Wie Ft8Rufzeichen: bei „CQ [DX|NA|…] RUF …" der Ruf nach dem
 *  CQ-Zusatz, sonst das zweite Wort. Spitzklammern (Hash) weg. */
export function absender(text) {
  const w = String(text || '').trim().toUpperCase().split(/\s+/).filter(Boolean);
  if (!w.length) { return ''; }
  let ruf = '';
  if (w[0] === 'CQ' || w[0] === 'QRZ' || w[0] === 'DE') {
    // „CQ DX OE5SOS JN78": ein Zusatz aus Buchstaben (1–4) oder drei Ziffern.
    const zusatz = w.length > 2 && /^([A-Z]{1,4}|\d{3})$/.test(w[1] || '');
    ruf = zusatz ? w[2] : w[1];
  } else {
    ruf = w[1] || '';
  }
  ruf = (ruf || '').replace(/[<>]/g, '');
  // Ein Rufzeichen hat mindestens eine Ziffer und einen Buchstaben.
  return /\d/.test(ruf) && /[A-Z]/.test(ruf) && ruf.length >= 3 ? ruf : '';
}

export class Ft8Lokal {
  /**
   * @param {object} o
   *   jetzt():   Millisekunden UTC (Date.now, im Pruefstand austauschbar)
   *   worker():  liefert einen Worker (oder ein Objekt mit postMessage/onmessage)
   *   beiFund(): wird nach jedem Fenster mit den neuen Zeilen gerufen
   */
  constructor(o = {}) {
    this.jetzt = o.jetzt || (() => Date.now());
    this.machWorker = o.worker || null;
    this.beiFund = o.beiFund || (() => {});
    this.ton = new Float32Array(RATE * PUFFER_S);
    this.schreib = 0;             // naechste Schreibstelle (fortlaufend)
    this.letzteZeit = 0;          // UTC-ms der zuletzt geschriebenen Probe
    this.modus = '';              // '' = aus, sonst FT8/FT4/FT2
    this.dialHz = 0;
    this.naechsteGrenze = 0;
    this.zeilen = [];             // { ruf, text, hz, snr, dt, mode, zeit }
    this.arbeiter = null;
    this.belegt = false;
    this.bereit = false;
    this.wache = null;
    this.uhr = null;
  }

  /** Betriebsart des Dekoders setzen; '' schaltet ab. */
  stellen(modus, dialHz) {
    this.dialHz = dialHz || 0;
    if (modus === this.modus) { return; }
    this.modus = modus;
    this.naechsteGrenze = 0;
    if (!modus) { clearTimeout(this.uhr); this.uhr = null; return; }
    // Den Worker gleich anlegen: ein Modul-Worker braucht beim ersten Mal
    // Zeit zum Laden, und ein Fenster, das in diese Zeit faellt, darf nicht
    // haengen bleiben.
    this._arbeiterHolen();
    this._planen();
  }

  /** Ton anlegen: Proben bei `rate`, gerade angekommen. */
  ton12k(vals, rate = RATE, kanaele = 1) {
    if (!this.modus || !vals || !vals.length) { return; }
    const n = Math.floor(vals.length / kanaele);
    const schritt = rate / RATE;              // 48000 -> 4, 24000 -> 2
    const ganz = Math.round(schritt);
    const skal = vals instanceof Int16Array ? 1 / 32768 : 1;
    let k = 0;
    for (let i = 0; i + ganz <= n || (ganz === 1 && i < n); i += ganz) {
      // Mittelwert ueber die Gruppe: grob, aber ohne Rueckfaltung von
      // allem ueber 6 kHz, und FT8 liegt unter 3 kHz.
      let s = 0;
      for (let j = 0; j < ganz; j++) { s += vals[(i + j) * kanaele] * skal; }
      this.ton[this.schreib % this.ton.length] = s / ganz;
      this.schreib++; k++;
    }
    this.letzteZeit = this.jetzt();
    return k;
  }

  /** Zeilen in der Form von spots.js (spotLesen), Alter ab jetzt. */
  spotZeilen(quelle, dialHz, meinRuf = '') {
    const t = this.jetzt();
    this.zeilen = this.zeilen.filter((z) => (t - z.zeit) / 1000 < LEBEN_S);
    return this.zeilen
      .filter((z) => !dialHz || Math.abs(z.dial - dialHz) < 1)
      .map((z) => ({
        ruf: z.ruf, quelle, mode: z.mode, hz: z.hz, snr: z.snr, dt: z.dt,
        kommentar: z.mode + ' ' + z.text, alterSek: Math.round((t - z.zeit) / 1000),
        anMich: anMich(z.text, meinRuf), lokal: true,
      }));
  }

  _planen() {
    clearTimeout(this.uhr);
    if (!this.modus) { return; }
    const lang = FENSTER_S[this.modus] * 1000;
    const t = this.jetzt();
    const grenze = Math.ceil(t / lang) * lang;
    this.naechsteGrenze = grenze;
    this.uhr = setTimeout(() => this._fensterZu(grenze), Math.max(0, grenze + NACHLAUF_MS - t));
  }

  /** Das Fenster [grenze − lang, grenze) aus dem Puffer schneiden. */
  fenster(grenze) {
    const lang = FENSTER_S[this.modus];
    const n = Math.round(lang * RATE);
    // Die letzte Probe gehoert zu letzteZeit; rueckwaerts bis zur Grenze.
    const hinterGrenze = Math.round((this.letzteZeit - grenze) / 1000 * RATE);
    const ende = this.schreib - Math.max(0, hinterGrenze);
    const anfang = ende - n;
    if (anfang < 0 || this.schreib - anfang > this.ton.length) { return null; }
    // Fehlt Ton (Luecke laenger als 1 s am Ende), lohnt das Dekodieren nicht.
    if (this.jetzt() - this.letzteZeit > 1500) { return null; }
    const aus = new Float32Array(n);
    for (let i = 0; i < n; i++) { aus[i] = this.ton[(anfang + i) % this.ton.length]; }
    return aus;
  }

  _fensterZu(grenze) {
    const modus = this.modus;
    const dial = this.dialHz;
    this._planen();
    if (!modus || this.belegt) { return; }
    const proben = this.fenster(grenze);
    if (!proben) { return; }
    const arbeiter = this._arbeiterHolen();
    if (!arbeiter || !this.bereit) { return; }
    this.belegt = true;
    // Kommt keine Antwort (Worker abgestuerzt oder verschluckt), nicht fuer
    // immer sperren: nach 5 s neu anlegen.
    clearTimeout(this.wache);
    this.wache = setTimeout(() => this._arbeiterWeg(), 5000);
    arbeiter.postMessage({ proben, modus, dial, grenze }, [proben.buffer]);
  }

  _arbeiterHolen() {
    if (!this.arbeiter && this.machWorker) {
      const a = this.machWorker();
      this.arbeiter = a;
      this.bereit = false;
      a.onmessage = (e) => { if (this.arbeiter === a) { this._ergebnis(e.data); } };
      a.onerror = () => { if (this.arbeiter === a) { this._arbeiterWeg(); } };
    }
    return this.arbeiter;
  }

  _arbeiterWeg() {
    clearTimeout(this.wache);
    this.wache = null;
    const a = this.arbeiter;
    this.arbeiter = null;
    this.bereit = false;
    this.belegt = false;
    if (a && typeof a.terminate === 'function') { a.terminate(); }
  }

  _ergebnis(d) {
    if (d && d.bereit) { this.bereit = true; return; }
    clearTimeout(this.wache);
    this.wache = null;
    this.belegt = false;
    if (!d || !Array.isArray(d.funde)) { return; }
    const neu = [];
    for (const f of d.funde) {
      const ruf = absender(f.text);
      if (!ruf) { continue; }
      neu.push({
        ruf, text: f.text, mode: d.modus, dial: d.dial,
        hz: Math.round(d.dial + f.freqHz), snr: Math.round(f.snrDb), dt: Math.round(f.dtS * 10) / 10,
        zeit: d.grenze,
      });
    }
    // Ein Rufzeichen eine Zeile: im selben Fenster der staerkste Fund, ueber
    // die Fenster der juengste (sonst stuende es in der Spot List und im
    // Panadapter mehrfach).
    const jeRuf = new Map();
    for (const n of neu) {
      const da = jeRuf.get(n.ruf);
      if (!da || n.snr > da.snr) { jeRuf.set(n.ruf, n); }
    }
    const frisch = [...jeRuf.values()];
    const alt = this.zeilen.filter((z) => !jeRuf.has(z.ruf));
    this.zeilen = alt.concat(frisch);
    this.beiFund(frisch);
  }
}
