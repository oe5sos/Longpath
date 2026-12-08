// tci.js — Longpath Handfunke: der Draht zum TCI-Server.
//
// Kein Bauwerkzeug, keine Abhaengigkeiten. Laeuft in Safari auf dem iPhone
// genauso wie im Pruefbrowser.
//
// Der Draht ist im eigenen Netz ein WebSocket und von draussen eine
// WebRTC-Verbindung durch den Rendezvous (fernzugriff.js). Beide sehen von
// hier aus gleich aus — darum steht unten `oeffneLeitung(url)` statt
// `new WebSocket(url)`, und sonst hat sich an dieser Datei nichts geaendert.
//
// Der Binaerrahmen ist byte-genau der aus TciBinaryFrame.h:
//   64-Byte-Kopf, 16 x uint32 little-endian
//   Offset  0 receiver · 4 sampleRate · 8 sampleType · 20 length · 24 streamType
//   sampleType 0=Int16 1=Int24 2=Int32 3=Float32
//   streamType 0=IQ 1=RX-Ton 2=TX-Ton 3=TX_CHRONO 4=Lineout
//   length zaehlt ALLE Werte des Rahmens, nicht je Kanal.
// Laut Kopfkommentar dort sind sampleRate und channels bei FREMDEN Servern
// unbrauchbar; Longpath fuellt sie korrekt. Wir verlassen uns trotzdem nicht
// darauf und nehmen die Raten aus dem Textkanal — dann laeuft die Seite auch
// gegen Thetis und ExpertSDR.

import { oeffneLeitung } from './fernzugriff.js';

export const HDR = 64;

/**
 * Ein Feld fuer einen TCI-Befehl sicher machen.
 *
 * Befehle sind durch `;` getrennt und ihre Felder durch `,`. Steht eines
 * dieser Zeichen in einem Wert, wird aus EINEM Befehl ZWEI:
 *
 *     log_qso:OE5SOS;trx:0,true   ->   log_qso:OE5SOS   +   trx:0,true
 *
 * Der zweite ist der Sendebefehl. Am anderen Ende haengt eine Antenne.
 *
 * Erreichbar ist das nicht nur mit der Tastatur: `qsoOeffnenMit()` fuellt
 * das Rufzeichenfeld aus einem SPOT, und Spots kommen aus einem Telnet-Strom
 * von einem fremden Rechner. Longpath sichert seine Seite seit dem
 * 2026-10-07 (`TciFeld::sicher`) -- das hier ist die andere Seite derselben
 * Naht, und beide gehoeren gesichert: wer sich auf die Gegenseite verlaesst,
 * verlaesst sich darauf, dass sie nie aelter ist als man selbst.
 *
 * 64 Zeichen, wie `TciFeld::kMaxZeichen`. Das laengste Rufzeichen der Welt
 * hat elf.
 */
export function feld(wert) {
  return String(wert === undefined || wert === null ? '' : wert)
    .replace(/[;,\r\n\t\x00-\x1f]/g, '')
    .trim()
    .slice(0, 64);
}

import { sollNeuVerbinden } from './aufwachen.js';

export class TciLink extends EventTarget {
  constructor() {
    super();
    this.ws = null;
    this.url = '';
    this.wanted = false;         // will der Bediener verbunden sein?
    this.retryMs = 1000;
    this.retryTimer = null;
    this.ready = false;          // ready; aus dem Init-Burst gesehen
    this.letzteDaten = 0;        // Zeitstempel der letzten Nachricht
    this.schliessCode = null;    // warum der Server zuletzt zumachte
    this.schliessGrund = '';

    // Zustand, wie ihn der Server meldet. Nichts hiervon wird geraten:
    // jeder Wert kommt aus einer Zeile des Servers.
    this.st = {
      device: '', protocol: '',
      ft8Status: null,           // ft8_status_ist: (Longpath 2026-12-08)
      ft8WfMac: null,            // dort Feld 2: Ft8/Wasserfall am Mac
      ft8Passes: null,           // dort Feld 3: Ft8/Durchgaenge
      ft8Funde: [],              // ft8_fund: (Longpath 2026-12-08), aelteste vorne
      meinRuf: '',               // mein_ruf: (nur die Flex-Bruecke, 2026-12-07)
      vfo: [[0, 0], [0, 0]],     // [trx][kanal]
      mode: ['', ''],
      filter: [[0, 0], [0, 0]],  // [trx][lo,hi]
      mox: false, tune: false, split: false,
      // RIT/XIT je Empfaenger; null = noch nicht gemeldet (Init-Burst
      // schickt sie, TciProtocol buildRitEnableLine & Co.).
      lock: [null, null],
      rit: [null, null], ritHz: [null, null],
      xit: [null, null], xitHz: [null, null],
      // Aufbereitung und AGC je Empfaenger, ebenfalls nur vom Server
      // (Init-Burst + Gegenmeldung). nrIdx ist Longpaths Platznummer auf
      // dem Draht: 0 NR1, 1 NR2, 2 NR3, 3 NR4, 4 DFNR, 5 BNR, 6 MNR, 7 NNR
      // (RadioModel::rxNrIndex). agcMode wie gesendet: fast/normal/slow/long/off/custom.
      nb: [null, null], nr: [null, null], nrIdx: [null, null], anf: [null, null],
      apf: [null, null], bin: [null, null], balance: [null, null],
      sql: [null, null], sqlDb: [null, null],
      agcMode: [null, null], agcGain: [null, null],
      drive: null, tuneDrive: null,
      volume: null,              // dB, global
      stationStumm: null,        // Hauptausgang am Mac stumm? null = unbekannt
      rxVolume: [null, null],
      dds: [null, null],           // Mitte des Spektrumbildes je Empfaenger
    smeter: [null, null],
    angemeldet: false,           // auth:ok gesehen
    audioTyp: null,              // aus dem Text-Echo (unzuverlaessig, s.u.)
    audioTypRahmen: null,        // was WIRKLICH im Binaerkopf steht
    spektrumBestaetigt: false,   // Server hat spectrum_start zurueckgemeldet
    // Die WIRKLICHE Spanne des Bildes, vom Server gemeldet.
    //   null = noch nichts gehoert (dann gilt unser Wunsch)
    //      0 = volle Breite, Spanne unbekannt (dann gilt die I/Q-Rate)
    //    > 0 = genau diese Hertz
    spektrumSpanneHz: null,
    spektrumPunkte: null,        // die Punktzahl, auf die er geklemmt hat
    spektrumFps: null,
      txPower: null, txSwr: null, txSensorZeit: 0,
      txAlc: null, txAlcZeit: 0,   // tx_alc (Longpath-eigen, nur beim Senden)
      iqRate: null, audioRate: null,
      modes: [],
    };

    // Datenzaehler fuer die Fusszeile — was die Leitung wirklich kostet.
    this.bytes = { iq: 0, audio: 0, spec: 0, text: 0 };
    this._lastTick = 0;
    this.rate = { iq: 0, audio: 0, spec: 0, text: 0, einBps: 0, ausBps: 0 };
    // Was die App selbst hinausschickt (Befehle, Mikrofon) -- fuer das
    // ▲ in der Kopfzeile wie ConnectionSegment am Mac.
    this.bytesAus = 0;
  }

  // ── Verbindung ────────────────────────────────────────────────────────────
  connect(url) {
    this.url = url;
    this.wanted = true;
    this._open();
  }

  disconnect() {
    this.wanted = false;
    clearTimeout(this.retryTimer);
    if (this.ws) { try { this.ws.close(); } catch (e) {} }
    this.ws = null;
    this.ready = false;
    this._emit('state');
  }

  _open() {
    // Einen Vorgaenger ZUERST entschaerfen, dann schliessen. Sonst feuert sein
    // onclose gleich darauf und legt einen zweiten Wiederholungs-Timer an, der
    // spaeter eine laengst stehende Verbindung wegraeumt.
    if (this.ws) {
      const alt = this.ws;
      alt.onopen = alt.onclose = alt.onerror = alt.onmessage = null;
      this.ws = null;
      try { alt.close(); } catch (e) {}
    }
    // Ein laufender Wiederholungs-Timer hat ab hier keinen Auftrag mehr.
    clearTimeout(this.retryTimer);

    let ws;
    try { ws = oeffneLeitung(this.url); }
    catch (e) { this._retry(); return; }
    ws.binaryType = 'arraybuffer';
    this.ws = ws;

    ws.onopen = () => {
      if (this.ws !== ws) { return; }
      // ENTSCHEIDEND: den Wiederholungs-Timer abbestellen. Ohne diese Zeile
      // ueberlebt ein Timer aus einem frueheren Fehlversuch den geglueckten
      // Aufbau und ruft eine Sekunde spaeter _open(), das die eben stehende
      // Verbindung wieder zumacht — und so fort, im Sekundentakt.
      //
      // Am echten Geraet am 2026-09-30 gesehen: der Server protokollierte
      // connect/disconnect im Sekundentakt, die Stroeme kamen je knapp eine
      // Sekunde lang. Genau dieser Fall trifft ein Telefon, das aus dem
      // Ruhezustand kommt: der erste Versuch scheitert, der zweite traegt.
      clearTimeout(this.retryTimer);
      this.retryMs = 1000;
      this._emit('open');
    };
    ws.onclose = (ev) => {
      // Ein veralteter Socket darf den Zustand des aktuellen nicht anfassen.
      if (this.ws !== ws) { return; }
      // Grund festhalten: der Server trennt mit 1008 und einem Klartext,
      // wenn die Anmeldung dreimal scheiterte. Ohne das steht die Seite
      // stumm da und der Bediener raet.
      this.schliessCode  = ev && ev.code;
      this.schliessGrund = (ev && ev.reason) || '';
      this.ready = false;
      // Was nur Longpath meldet (tx/rx_fuss_ist, 2026-12-08), gilt nur fuer
      // diese Verbindung: die naechste kann die Bruecke oder ein aelteres
      // Longpath sein, und dann darf kein alter Wert stehen bleiben.
      this.st.agcT = null; this.st.rxFuss = null; this.st.txFuss = null;
      // Longpath schickt den Vorrat bei der naechsten Anmeldung neu.
      this.st.ft8Funde = [];
      this.st.ft8Status = null; this.st.ft8WfMac = null; this.st.ft8Passes = null;
      this.st.angemeldet = false;
      this._emit('state');
      this._retry();
    };
    ws.onerror = () => { /* onclose folgt ohnehin */ };
    ws.onmessage = (ev) => {
      // Wann zuletzt ueberhaupt etwas kam. Ein WebSocket kann minutenlang
      // offen stehen, nachdem die Gegenstelle weg ist; nur die Daten sagen
      // die Wahrheit.
      this.letzteDaten = performance.now();
      if (typeof ev.data === 'string') {
        this.bytes.text += ev.data.length;
        // Ein Rahmen kann mehrere Befehle tragen, mit ';' getrennt.
        for (const part of ev.data.split(';')) {
          const line = part.trim();
          if (line) this._onText(line);
        }
      } else {
        this._onBinary(ev.data);
      }
    };
  }

  /**
   * Zurueck aus dem Hintergrund: sofort wieder versuchen, ohne den
   * gewachsenen Abstand abzuwarten.
   *
   * Entschieden wird in aufwachen.js -- und zwar NICHT am `readyState`
   * allein: iOS friert die Seite ein, die Gegenseite raeumt auf, und der
   * Socket meldet noch OFFEN. Wer darauf wartet, dass `onclose` kommt,
   * wartet unter Umstaenden ewig.
   *
   * @param {number} stilleMs wie lange schon nichts mehr ankam
   * @returns {boolean} true, wenn neu verbunden wurde
   */
  nachDemAufwachen(stilleMs) {
    const zustand = this.ws ? this.ws.readyState : null;
    if (!sollNeuVerbinden({ gewollt: this.wanted, zustand, stilleMs })) {
      return false;
    }
    // Den Abstand zuruecksetzen: er ist beim Schlafen gewachsen, und das
    // Telefon ist gerade JETZT in der Hand.
    this.retryMs = 500;
    this._open();
    return true;
  }

  _retry() {
    if (!this.wanted) return;
    clearTimeout(this.retryTimer);
    this.retryTimer = setTimeout(() => this._open(), this.retryMs);
    // Sanft ansteigen, aber nie laenger als 10 s — ein Handy kommt aus dem
    // Ruhezustand zurueck und soll dann schnell wieder da sein.
    this.retryMs = Math.min(this.retryMs * 1.7, 10000);
  }

  send(cmd) {
    if (this.ws && this.ws.readyState === 1) {
      const t = cmd.endsWith(';') ? cmd : cmd + ';';
      this.bytesAus += t.length;
      this.ws.send(t);
    }
  }

  // ── Textkanal ─────────────────────────────────────────────────────────────
  _onText(line) {
    const i = line.indexOf(':');
    const name = (i < 0 ? line : line.slice(0, i)).toLowerCase();
    const args = i < 0 ? [] : line.slice(i + 1).split(',').map(s => s.trim());
    const num = (k) => { const v = parseFloat(args[k]); return isNaN(v) ? null : v; };
    const int = (k) => { const v = parseInt(args[k], 10); return isNaN(v) ? null : v; };
    const bool = (k) => (args[k] || '').toLowerCase() === 'true';
    const s = this.st;

    switch (name) {
      case 'device':          s.device = args[0] || ''; break;
      case 'protocol':        s.protocol = args.join(','); break;
      case 'mein_ruf':        s.meinRuf = (args[0] || '').trim().toUpperCase(); break;
      case 'modulations_list': s.modes = args.filter(Boolean); break;
      // FT8-Funde wie die Fundliste am Mac (Longpath 2026-12-08): jede
      // Dekodierung eine Zeile. Die Bruecke kennt `ft8_fund:` nicht und
      // schweigt -- dann bleibt die Liste bei den Spots wie bisher.
      case 'ready':           this.ready = true; this.send('ft8_fund:1;'); this._emit('ready'); break;
      // ft8_fund:<periode s>,<modus>,<snr>,<dt>,<ton hz>,<freq mhz>,<neues land>,
      //          <land>,<locator>,<an mich>,<neues grid>,<ruf>,<nachricht>;
      // Die Statuszeile des FT8-Fensters (Longpath 2026-12-08), uebersetzt.
      // Feld 2: ob das FT8-Fenster am Mac seinen Wasserfall zeigt.
      case 'ft8_status_ist':  s.ft8Status = args[0] || ''; s.ft8WfMac = args[1] === '1' ? true : args[1] === '0' ? false : null;
                              { const n = parseInt(args[2], 10); s.ft8Passes = n >= 1 && n <= 3 ? n : null; }
                              this._emit('ft8status'); break;
      case 'ft8_fund': {
        const f = { t: int(0), modus: args[1] || '', snr: int(2), dt: num(3), ton: int(4), mhz: num(5),
                    neuesLand: args[6] === '1', land: args[7] || '', loc: args[8] || '',
                    anMich: args[9] === '1', neuesGrid: args[10] === '1', ruf: args[11] || '',
                    msg: args.slice(12).join(',') };
        if (f.t === null || !f.msg) { break; }
        s.ft8Funde.push(f);
        if (s.ft8Funde.length > 400) { s.ft8Funde.splice(0, s.ft8Funde.length - 400); }
        this._emit('ft8fund', f);
        break;
      }
      // Longpath-eigen (PR #184): die Antwort auf `log_qso:`. Sie wird
      // durchgereicht, nicht hier gedeutet — was damit geschieht, entscheidet
      // die Seite. Wichtig ist nur, dass sie ANKOMMT: ohne Antwort wuesste
      // das Blatt nicht, ob der Kontakt in der Datei steht, und muesste den
      // Erfolg behaupten.
      case 'log_qso_ok':      this._emit('qso', { ok: true,  text: args[0] || '' }); break;
      case 'log_qso_err':     this._emit('qso', { ok: false, text: args[0] || '' }); break;
      // Ins Logbuch SEHEN (2026-10-04). Je Kontakt eine Zeile, dann der
      // Abschluss mit der Anzahl — die Seite darf eine Liste erst zeigen,
      // wenn beide uebereinstimmen (siehe Sammelstelle in logbuch.js).
      // Durchgereicht, nicht gedeutet: hier wird nichts gezaehlt und
      // nichts gesammelt, damit es EINE Stelle bleibt.
      case 'log_qso_zeile':   this._emit('logzeile', { args }); break;
      case 'log_last_ok':     this._emit('logende', { anzahl: int(0) }); break;
      case 'log_last_err':    this._emit('logende', { anzahl: null, text: args[0] || '' }); break;
      case 'log_dup_ok':      this._emit('logdupe', { args }); break;
      case 'log_worked_ist':  this._emit('logworked', { args }); break;
      case 'log_worked_err':  this._emit('logworked', { args: null }); break;
      case 'rotor_ziele_ist': this._emit('rotorziele', { args }); break;
      case 'log_dup_err':     this._emit('logdupe', { args: null, text: args[0] || '' }); break;
      // Spots im Bild (2026-10-05). Gleiche Form wie log_last: je Spot eine
      // Zeile, dann der Abschluss mit der Anzahl. Auch hier wird hier nichts
      // gesammelt und nichts gedeutet -- das macht die Sammelstelle.
      case 'spot_zeile':      this._emit('spotzeile', { args }); break;
      case 'spots_ok':        this._emit('spotsende', { anzahl: int(0) }); break;
      case 'spots_err':       this._emit('spotsende', { anzahl: null, text: args[0] || '' }); break;
      // Der Rotor (2026-10-05). Durchgereicht, nicht gedeutet.
      case 'rotor_ist':       this._emit('rotor', { args }); break;
      case 'rotor_ok':        this._emit('rotorok', { text: args[0] || '' }); break;
      case 'rotor_err':       this._emit('rotorfehler', { text: args[0] || '' }); break;
      // rotor_peilung:<ruf>,<grad>,<km>,<land>;  /  rotor_peilung_err:<ruf>,<grund>;
      // Nur eine Auskunft (TciServer, 2026-11-26) -- gedreht wird weiter
      // ausschliesslich ueber rotor_to.
      case 'rotor_peilung':     this._emit('peilung', { args }); break;
      case 'rotor_peilung_err': this._emit('peilungfehler', { args }); break;
      // Die Antenne (2026-11-29, Longpath-eigen). Durchgereicht, nicht
      // gedeutet -- das macht antenne.js.
      // tx_fuss_ist:<mikrofon>,<profil>,<bandbreite>; (2026-12-08) -- die
      // Fusszeile des TX-Reiters wie TxApplet. Nur gelesen.
      case 'tx_fuss_ist':     s.txFuss = args; this._emit('txfuss', { args }); break;
      // Feld 7 (Longpath 2026-12-08): AGC-T wie RxApplet (-160..0); wer es
      // meldet, nimmt auch `agc_t:` an (reglerBereich in app.js).
      case 'rx_fuss_ist':     { const v = parseInt(args[6], 10); s.agcT = Number.isFinite(v) ? v : null; s.rxFuss = args;
                                this._emit('rxfuss', { args }); break; }
      case 'antenna_list':    this._emit('antliste', { args }); break;
      case 'antenna_ist':     this._emit('antist', { args }); break;
      case 'antenna_ok':      this._emit('antok', { args }); break;
      case 'antenna_err':     this._emit('antfehler', { text: args.slice(1).join(',') }); break;
      // Ein abgelehnter Sendewunsch, mit Grund. Bis zum 2026-10-04 kam
      // hier gar nichts, und ein stummes Nein ist auf einer
      // Fernbedienung nicht von einem Defekt zu unterscheiden.
      // Die Bandtaste (2026-11-30): band_ok heisst nur „angenommen", wohin es
      // ging, sagen vfo:/modulation:. band_stapel: ist die Zeile, die der
      // Mac als Hinweis zeigt („40m: 7.185 LSB · 5 of 6").
      case 'band_ok':         this._emit('bandok', { args }); break;
      case 'band_err':        this._emit('bandfehler', { text: args.slice(1).join(',') }); break;
      case 'band_stapel':     this._emit('bandstapel', { text: args.slice(1).join(',') }); break;
      // Speicherkanaele (2026-11-30): Zeile fuer Zeile, dann der Abschluss.
      case 'memory_zeile':     this._emit('memzeile', { args }); break;
      case 'memory_list_ok':   this._emit('memende', { anzahl: int(0) }); break;
      case 'memory_recall_ok': this._emit('memok', { nr: int(0) }); break;
      case 'memory_err':       this._emit('memfehler', { text: args.join(',') }); break;
      case 'tx_err':          this._emit('txfehler', { text: args[0] || '' }); break;
      // Der Server bestaetigt eine geglueckte Anmeldung und schickt erst
      // danach den Init-Burst. Bei falschem Token schweigt er und trennt nach
      // dem dritten Versuch — deshalb ist das Ausbleiben dieser Zeile das
      // einzige Zeichen, an dem die Seite ein falsches Token erkennen kann.
      case 'auth':            if ((args[0] || '').toLowerCase() === 'ok') {
                                s.angemeldet = true; this._emit('state');
                              } break;

      case 'vfo': {
        const t = int(0), ch = int(1), hz = int(2);
        if (t !== null && ch !== null && hz !== null && s.vfo[t]) s.vfo[t][ch] = hz;
        break;
      }
      case 'modulation': { const t = int(0); if (t !== null) s.mode[t] = args[1] || ''; break; }
      case 'rx_filter_band': {
        const t = int(0);
        if (t !== null && s.filter[t]) s.filter[t] = [int(1), int(2)];
        break;
      }
      case 'trx':   s.mox   = bool(1); break;
      case 'tune':  s.tune  = bool(1); break;
      case 'split_enable': s.split = bool(1); break;
      // VFO-Sperre: dieselbe wie LOCK am Mac (SliceModel::locked). Longpath
      // meldet `lock:rx,bool;` und zusaetzlich `vfo_lock:rx,ch,bool;`.
      case 'lock':        { const t = int(0); if (t !== null && t < 2) s.lock[t] = bool(1); break; }
      case 'vfo_lock':    { const t = int(0); if (t !== null && t < 2) s.lock[t] = bool(2); break; }
      case 'rit_enable':  { const t = int(0); if (t !== null && t < 2) s.rit[t]   = bool(1); break; }
      case 'xit_enable':  { const t = int(0); if (t !== null && t < 2) s.xit[t]   = bool(1); break; }
      case 'rit_offset':  { const t = int(0); if (t !== null && t < 2) s.ritHz[t] = int(1); break; }
      case 'xit_offset':  { const t = int(0); if (t !== null && t < 2) s.xitHz[t] = int(1); break; }
      case 'rx_nb_enable':  { const t = int(0); if (t !== null && t < 2) s.nb[t]  = bool(1); break; }
      // APF und BIN (2026-12-03): Longpath meldet beide (TciServer.cpp), die
      // Flex-Bruecke nicht -- dann bleibt null und die App zeigt keinen Knopf.
      case 'rx_apf_enable': { const t = int(0); if (t !== null && t < 2) s.apf[t] = bool(1); break; }
      case 'rx_bin_enable': { const t = int(0); if (t !== null && t < 2) s.bin[t] = bool(1); break; }
      // L/R (rx_balance:rx,kanal,-40..40); Longpath schickt beide Kanaele gleich.
      case 'rx_balance':    { const t = int(0); if (t !== null && t < 2 && int(1) === 0) s.balance[t] = num(2); break; }
      // PA-Spannung und -Temperatur (2026-12-03): kein TCI-Befehl, die Flex-Bruecke
      // schickt sie aus den Flex-Metern RAD:+13.8A / RAD:PATEMP. Leer = unbekannt.
      // Laufzeit (Bruecke/Attrappe antworten auf ping:<ms> sofort). Gemittelt
      // ueber die letzten fuenf wie smoothedRttMs am Mac, damit die Zahl ruhig steht.
      case 'pong': {
        const t0 = num(0);
        if (t0 !== null) {
          s.rttListe = (s.rttListe || []).concat(Date.now() - t0).slice(-5);
          s.rttZeit = Date.now();
        }
        break;
      }
      case 'pa_sensors':    { s.paVolt = num(0); s.paTemp = num(1); s.paZeit = Date.now(); break; }
      case 'rx_anf_enable': { const t = int(0); if (t !== null && t < 2) s.anf[t] = bool(1); break; }
      case 'rx_nr_enable':  { const t = int(0); if (t !== null && t < 2) s.nr[t]  = bool(1); break; }
      case 'rx_nr_enable_ex': {
        const t = int(0);
        if (t !== null && t < 2) { s.nr[t] = bool(1); if (bool(1) && int(2) !== null) s.nrIdx[t] = int(2); }
        break;
      }
      case 'sql_enable':  { const t = int(0); if (t !== null && t < 2) s.sql[t]   = bool(1); break; }
      case 'sql_level':   { const t = int(0); if (t !== null && t < 2) s.sqlDb[t] = num(1); break; }
      case 'agc_mode':    { const t = int(0); if (t !== null && t < 2) s.agcMode[t] = (args[1] || '').toLowerCase(); break; }
      case 'agc_gain':    { const t = int(0); if (t !== null && t < 2) s.agcGain[t] = int(1); break; }

      // Die drei, die bis 2026-09-30 fehlten (PR #145).
      case 'drive':       s.drive     = int(1); break;
      case 'tune_drive':  s.tuneDrive = int(1); break;

      case 'volume':      s.volume = num(0); break;
      // Hauptausgang der Station stumm (2026-11-30): Longpath legt TCI
      // `mute:` auf den Lautsprecherknopf am Mac (Thetis MUT).
      case 'mute':        s.stationStumm = bool(0); break;
      case 'rx_volume':   { const t = int(0); if (t !== null) s.rxVolume[t] = num(2); break; }

      // Bestaetigung des Spektrum-Abonnements. Longpath schickt sie mit
      // den TATSAECHLICH geltenden Werten zurueck (TciServer.cpp, kSpecStart)
      // — ein fremder Server kennt den Befehl nicht und schweigt. Genau
      // daran, und nicht am Ausbleiben von Daten, gehoert der Rueckfall auf
      // rohes I/Q festgemacht.
      case 'spectrum_start': {
        const t2 = int(0);
        if (t2 !== null) {
          s.spektrumBestaetigt = true;
          s.spektrumPunkte = int(1);
          s.spektrumFps    = int(2);
        }
        break;
      }
      case 'spectrum_stop':
        s.spektrumBestaetigt = false; s.spektrumSpanneHz = null; break;

      // Die Spanne, die WIRKLICH im Bild steckt (Longpath-eigen).
      //
      // Noetig, weil der Server unseren Wunsch anheben kann: die Punktzahl
      // ist eine Untergrenze fuer die Zahl der Bins, und ohne bekannte
      // Abtastrate beschneidet er gar nicht. Rechneten wir weiter mit dem
      // Wunsch, saessen Abstimmstrich, Durchlassband und das Schieben des
      // Wasserfalls still daneben.
      case 'spectrum_span': {
        const t3 = int(0);
        if (t3 !== null) { s.spektrumSpanneHz = int(1); }
        break;
      }

      // Mitte des Spektrumbildes (die DDC-Frequenz), NICHT die abgestimmte.
      // Beide fallen nur zusammen, solange nicht innerhalb der DDC-Breite
      // abgestimmt wird. Ohne diesen Wert weiss die Seite nicht, wo im Bild
      // die Empfangsfrequenz liegt — und zeichnete den Abstimmstrich stur in
      // die Mitte, wo er oft gar nicht hingehoert.
      case 'dds':             { const t2 = int(0); if (t2 !== null) s.dds[t2] = num(1); break; }

      case 'iq_samplerate':     s.iqRate    = int(0); break;
      case 'audio_samplerate':  s.audioRate = int(0); break;
      // Was der Server WIRKLICH schickt. Ein unbekannter Name liess ihn frueher
      // still auf float32 fallen — das Teuerste; app.js prueft daran, ob der
      // billige Ton angekommen ist, statt es zu hoffen.
      case 'audio_stream_sample_type': s.audioTyp = (args[0] || '').toLowerCase(); break;

      // Messwerte. Kommen erst nach `rx_sensors_enable:true` (siehe app.js).
      case 'rx_sensors': { const t = int(0); if (t !== null) s.smeter[t] = num(1); break; }
      // tx_sensors:<rx>,<micDbm>,<rmsW>,<peakW>,<swr>  (TciSensorManager::formatTxSensors)
      // Bis hierher las die Seite Feld 1 (Mikrofonpegel) als Leistung und Feld 2
      // (Watt) als SWR -- beides falsch, und beides war nirgends angezeigt.
      case 'tx_sensors': s.txPower = num(2); s.txSwr = num(4); s.txSensorZeit = performance.now(); break;
      // tx_alc:<rx>,<dB>  -- Longpath-eigen (2026-11-26), wie das ALC-Instrument
      // am Mac (TXA_ALC_AV). Kommt nur nach `tx_alc_enable:true`.
      case 'tx_alc': s.txAlc = num(1); s.txAlcZeit = performance.now(); break;
    }
    this._emit('state');
  }

  // ── Binaerkanal ───────────────────────────────────────────────────────────
  _onBinary(buf) {
    if (!buf || buf.byteLength < HDR) return;
    const h = new Uint32Array(buf, 0, 16);   // little-endian auf allen Zielen
    const receiver   = h[0];
    const sampleType = h[2];
    const length     = h[5];
    const streamType = h[6];
    // Kanalzahl nur uebernehmen, wenn sie plausibel ist. Der Kopfkommentar in
    // TciBinaryFrame.h warnt ausdruecklich: bei fremden Servern steht hier
    // Muell (beobachtet wurden 0, 1229 und das Bitmuster einer Fliesskommazahl
    // -- offenbar ein wiederverwendeter Puffer). Longpath fuellt es korrekt.
    const kopfKanaele = (h[7] === 1 || h[7] === 2) ? h[7] : 0;

    // Bytes je Wert. Der Spektrumstrom (100) traegt EIN Byte je Wert —
    // ohne diesen Fall rechnet die Pruefung darunter mit vier und
    // verwirft jeden Spektrumrahmen als unstimmig. Genau so passiert,
    // live gefunden: die Rahmen kamen an und fielen still durch.
    const bps = sampleType === 100 ? 1   // Spektrum, dBm+200
              : sampleType === 101 ? 1   // mu-law, ein Byte je Abtastung
              : sampleType === 0   ? 2
              : sampleType === 1   ? 3 : 4;
    const payload = buf.byteLength - HDR;
    // Lieber einen Rahmen verwerfen als falsch deuten: sagt der Kopf mehr
    // Werte an, als Bytes da sind, stimmt etwas nicht.
    if (length * bps > payload) return;

    const vals = this._values(buf, sampleType, length);
    if (!vals) return;

    if (streamType === 0)        { this.bytes.iq += buf.byteLength;
                                   this._emit('iq', { receiver, vals }); }
    else if (streamType === 1)   {
      this.bytes.audio += buf.byteLength;
      this._tonTypGesehen(sampleType);
      // Faellt der Kopf aus, aus der ausgehandelten Rate schliessen: wir
      // bitten um mono, also ist mono die bessere Annahme als stereo.
      const channels = kopfKanaele || 1;
      // Rate aus dem Kopf (Feld 1), fuer den FT8-Dekoder der App.
      this._emit('audio', { receiver, vals, channels, rate: h[1] || 0 });
    }
    else if (streamType === 100) { // fertiges Spektrum, Longpath-eigen
                                   this.bytes.spec += buf.byteLength;
                                   this._emit('spectrum', { receiver, vals }); }
    // 2/3/4 gehen uns als Empfaenger nichts an.
  }

  // Merkt sich den Probentyp des zuletzt empfangenen Tonrahmens.
  //
  // Warum nicht das Text-Echo: `audio_stream_sample_type:` kommt aus dem
  // GLOBALEN RadioModel, nicht aus der Sitzung (Durchsicht 2026-09-30). Es
  // meldet also, was irgendwo eingestellt ist, nicht was DIESE Verbindung
  // bekommt. Am 2026-09-30 live gesehen: der Client bat um mulaw8, das Echo
  // sagte int16, und die Nachfass-Pruefung schaltete daraufhin selbst auf
  // int16 zurueck — obwohl der Server mulaw8 durchaus geliefert haette.
  // Der Binaerkopf luegt nicht.
  _tonTypGesehen(sampleType) {
    if (this.st.audioTypRahmen !== sampleType) {
      this.st.audioTypRahmen = sampleType;
      this._emit('state');
    }
  }

  _values(buf, sampleType, length) {
    switch (sampleType) {
      case 3: return new Float32Array(buf, HDR, length);
      case 100: {
        // UInt8Dbm: ein Byte je Wert, dBm + 200. Longpath-eigen, nur im
        // Spektrumstrom. Das Maß stammt von piHPSDR und deckt -200..+55 dBm
        // bei 1 dB Auflösung ab — mehr sieht am Telefon ohnehin niemand.
        const src = new Uint8Array(buf, HDR, length);
        const out = new Float32Array(length);
        for (let i = 0; i < length; i++) out[i] = src[i] - 200;
        return out;
      }
      case 101: {
        // mu-law nach ITU-T G.711, ein Byte je Abtastung. Longpath-eigen;
        // halbiert den Tonstrom gegenueber Int16 (12 kHz mono: 24,9 -> 13,3
        // kB/s) und klingt an Funkempfang gleichwertig, weil der Fehler dem
        // Pegel folgt statt als fester Teppich liegenzubleiben.
        //
        // Die Tabelle wird beim ersten Rahmen einmal gebaut — 256 Werte, das
        // ist billiger als jede Rechnung je Abtastung.
        if (!this._mulaw) {
          this._mulaw = new Float32Array(256);
          for (let u = 0; u < 256; u++) {
            const inv = ~u & 0xFF;
            const vorzeichen = (inv & 0x80) ? -1 : 1;
            const segment = (inv >> 4) & 0x07;
            const mantisse = inv & 0x0F;
            // Umkehrung der Kodierung in TciBinaryFrame.cpp: Mantisse
            // zurueckschieben, halbes Quantisierungsintervall dazu, dann die
            // 0x84-Verschiebung wieder abziehen.
            let betrag = ((mantisse << 3) + 0x84) << segment;
            betrag -= 0x84;
            this._mulaw[u] = vorzeichen * betrag / 32768;
          }
        }
        const src = new Uint8Array(buf, HDR, length);
        const out = new Float32Array(length);
        for (let i = 0; i < length; i++) out[i] = this._mulaw[src[i]];
        return out;
      }
      case 0: {
        const src = new Int16Array(buf, HDR, length);
        const out = new Float32Array(length);
        for (let i = 0; i < length; i++) out[i] = src[i] / 32768;
        return out;
      }
      case 2: {
        const src = new Int32Array(buf, HDR, length);
        const out = new Float32Array(length);
        for (let i = 0; i < length; i++) out[i] = src[i] / 2147483648;
        return out;
      }
      case 1: {
        // Int24, dicht gepackt, little-endian mit Vorzeichen.
        const b = new Uint8Array(buf, HDR, length * 3);
        const out = new Float32Array(length);
        for (let i = 0; i < length; i++) {
          const o = i * 3;
          let v = b[o] | (b[o + 1] << 8) | (b[o + 2] << 16);
          if (v & 0x800000) v -= 0x1000000;
          out[i] = v / 8388608;
        }
        return out;
      }
      default: return null;
    }
  }

  // ── Datenraten je Sekunde ─────────────────────────────────────────────────
  tickRates(now) {
    if (!this._lastTick) { this._lastTick = now; return this.rate; }
    const dt = (now - this._lastTick) / 1000;
    if (dt < 1) return this.rate;
    // Was ueberhaupt ankam, zaehlt mindestens 1 kB/s. Gerundet stand ein
    // langsames Bild (unter 512 B/s, etwa in den ersten Sekunden) als 0 da,
    // und die Fusszeile meldete "kein bild", waehrend der Wasserfall lief.
    const kb = (b) => (b > 0 ? Math.max(1, Math.round(b / dt / 1024)) : 0);
    this.rate = {
      iq:    kb(this.bytes.iq),
      audio: kb(this.bytes.audio),
      spec:  kb(this.bytes.spec),
      text:  kb(this.bytes.text),
      einBps: (this.bytes.iq + this.bytes.audio + this.bytes.spec + this.bytes.text) / dt,
      ausBps: this.bytesAus / dt,
    };
    this.bytesAus = 0;
    this.bytes = { iq: 0, audio: 0, spec: 0, text: 0 };
    this._lastTick = now;
    return this.rate;
  }

  _emit(type, detail) { this.dispatchEvent(new CustomEvent(type, { detail })); }
}

// ── FFT, radix-2, in-place ───────────────────────────────────────────────────
// Das Telefon rechnet das nur, solange der Server kein fertiges Spektrum
// liefert. Sobald der schmale Spektrumrahmen steht, faellt das hier weg.
export class Fft {
  constructor(n) {
    this.n = n;
    this.cos = new Float32Array(n / 2);
    this.sin = new Float32Array(n / 2);
    for (let i = 0; i < n / 2; i++) {
      this.cos[i] = Math.cos(-2 * Math.PI * i / n);
      this.sin[i] = Math.sin(-2 * Math.PI * i / n);
    }
    // Blackman-Harris: schwache Traeger neben starken bleiben sichtbar.
    this.win = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const t = 2 * Math.PI * i / (n - 1);
      this.win[i] = 0.35875 - 0.48829 * Math.cos(t)
                  + 0.14128 * Math.cos(2 * t) - 0.01168 * Math.cos(3 * t);
    }
    this.rev = new Uint32Array(n);
    let bits = 0; while ((1 << bits) < n) bits++;
    for (let i = 0; i < n; i++) {
      let r = 0;
      for (let b = 0; b < bits; b++) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
      this.rev[i] = r;
    }
  }

  // iq: verschraenkt I,Q,I,Q… → Betrag in dB, fftshift (0 Hz in der Mitte)
  spectrum(iq, out) {
    const n = this.n, re = new Float32Array(n), im = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const j = this.rev[i], w = this.win[j];
      re[i] = iq[j * 2] * w;
      im[i] = iq[j * 2 + 1] * w;
    }
    for (let size = 2; size <= n; size <<= 1) {
      const half = size >> 1, step = n / size;
      for (let i = 0; i < n; i += size) {
        for (let j = i, k = 0; j < i + half; j++, k += step) {
          const c = this.cos[k], s = this.sin[k];
          const tr = re[j + half] * c - im[j + half] * s;
          const ti = re[j + half] * s + im[j + half] * c;
          re[j + half] = re[j] - tr; im[j + half] = im[j] - ti;
          re[j] += tr; im[j] += ti;
        }
      }
    }
    const half = n >> 1;
    for (let i = 0; i < n; i++) {
      const k = (i + half) % n;               // fftshift
      const p = re[k] * re[k] + im[k] * im[k];
      out[i] = 10 * Math.log10(p + 1e-20);
    }
    return out;
  }
}
