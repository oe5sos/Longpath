// app.js — Longpath Handfunke.
//
// Die Seite haelt KEINEN eigenen Zustand: alles, was angezeigt wird, kommt aus
// einer Zeile des Servers. Ein Knopfdruck schickt einen Befehl und wartet auf
// die Gegenmeldung, statt die Anzeige vorher umzustellen. Das kostet einen
// Wimpernschlag und erspart die Klasse von Fehlern, bei der das Telefon etwas
// anderes behauptet als das Geraet tut.

import { TciLink, Fft, feld } from './tci.js';
import { Mikrofon, mikrofonMoeglich } from './mikrofon.js';
import { Sammelstelle, zeileLesen, befundLesen, zeitKurz, dupeSatz, workedSatz, workedZeile }
  from './logbuch.js';
import { ABSCHNITTE as BP_ABSCHNITTE, MERKPUNKTE as BP_PUNKTE } from './bandplan.js';
import { ft8Liste, alterText, spotLesen, marken, trefferBei, trefferAufSchrift, FT8_QUELLE } from './spots.js';
import { Ft8Lokal } from './ft8-lokal.js';
import { Sendetasten, SENDEN, TUNE, ablehnText } from './sendetaste.js';
import { Zeichenbremse } from './ton-vorrang.js';
import { bildIstAlt } from './aufwachen.js';
import { desktopStarten } from './desktop.js';
import { listeLesen, istLesen, pillenText, fehlerText as antFehlerText,
         ALT_HINWEIS, WARTE_MS as ANT_WARTE_MS } from './antenne.js';
import { zeiger as zeigerBauen, sEinheiten, sText, SIG_KLEIN, SWR_KLEIN, kompassRund } from './instrument.js';
import { standLesen, zustandText, fehlerText as rotorFehlerText,
         peilungAus, peilungLesen, rufEingabe, istLocator, Sicherung as RotorSicherung,
         DREHT, zieleLesen, zielMenue, statusZeile } from './rotor.js';

const $ = (id) => document.getElementById(id);
const link = new TciLink();
// Fuer die Fehlersuche im Pruefbrowser erreichbar machen. Schadet auf dem
// Telefon nicht und erspart beim Nachsehen jedes Mal eine Sonde.
window.__link = link;
// Fuer die Pruefstaende: die gerade gezeichneten Spot-Marken (Runde 85).
window.__spotMarken = () => spotMarken;

// ── Baender: Anfang, Ende, Anzeigename ──────────────────────────────────────
// Nur die Baender, die Longpath auch kennt (IARU R1, Kurzwelle + 6 m).
const BAENDER = [
  { n: '160', von: 1810000,  bis: 2000000,  mitte: 1840000 },
  { n: '80',  von: 3500000,  bis: 3800000,  mitte: 3700000 },
  // 60 m: Grenzen wie Longpath (src/models/Band.cpp:89, 5330–5410 kHz),
  // Mitte auf der FT8-Frequenz 5357 kHz, dort ist am meisten los.
  { n: '60',  von: 5330000,  bis: 5410000,  mitte: 5357000 },
  { n: '40',  von: 7000000,  bis: 7200000,  mitte: 7100000 },
  { n: '30',  von: 10100000, bis: 10150000, mitte: 10120000 },
  { n: '20',  von: 14000000, bis: 14350000, mitte: 14200000 },
  { n: '17',  von: 18068000, bis: 18168000, mitte: 18120000 },
  { n: '15',  von: 21000000, bis: 21450000, mitte: 21250000 },
  { n: '12',  von: 24890000, bis: 24990000, mitte: 24940000 },
  { n: '10',  von: 28000000, bis: 29700000, mitte: 28400000 },
  { n: '6',   von: 50000000, bis: 52000000, mitte: 50150000 },
];

// Filtervorgaben: bewusst NICHT erfunden, sondern dieselben Breiten, die
// Longpath seit #139/#140 aus Thetis uebernommen hat.
const FILTER = {
  ssb:   [[1800, '1.8k'], [2400, '2.4k'], [2700, '2.7k'], [3100, '3.1k'], [3900, '3.9k']],
  cw:    [[100, '100'], [250, '250'], [400, '400'], [800, '800'], [1000, '1.0k']],
  digi:  [[1000, '1.0k'], [1500, '1.5k'], [2400, '2.4k'], [3000, '3.0k']],
  am:    [[5000, '5.0k'], [8000, '8.0k'], [10000, '10k'], [16000, '16k']],
};

// ── Sendefreigabe: der Riegel im Quelltext ──────────────────────────────────
//
// FALSE, bis Martin im Chat ausdruecklich freigibt (erste Sendung nur an der
// Dummy-Last, nie an der Antenne). Solange false, ist die Seite so tot wie
// zuvor: keine Entsicherung, kein `trx:…,true`, kein `tune:…,true`.
const SENDEN_FREIGABE = false;

const state = {
  trx: 0,
  afPct: 70,
  wfRow: 0,
  spec: null,
  specMin: -130, specMax: -30,
  token: '',                 // nur für den Netzweg nötig
  audioRate: 12000,          // ausgehandelt; 48000 wäre Faktor 16 teurer
  spanneHz: 48000,           // gezeigte Bandbreite; 0 = alles
  bildHalten: false,         // Bild einfrieren, solange abgestimmt wird
  wischZielHz: null,         // wohin der Finger gerade abstimmt (Kopfzeile)
  wischVersatzPx: 0,         // wie weit der Finger von der Mitte weg ist
  wfBoden: null,             // geglaetteter Rauschboden des Wasserfalls (dBm)
  // null = noch nicht versucht, true = 'playback' gesetzt, false = Behelf.
  // Die drei Zustaende muessen unterscheidbar bleiben: 'behelf' heisst, die
  // Schnittstelle fehlt und der Stummschalter greift wieder — das ist ein
  // Befund. 'noch nicht versucht' ist keiner.
  sitzungGesetzt: null,
  hfAbstand: null,           // geglaettet: staerkster Punkt minus Rauschboden (dB)
  tonTypPruefung: null,      // Nachfassen, falls mulaw8 nicht bestaetigt wird
  tonStartLaeuft: false,     // Riegel gegen doppelten AudioContext
  tonWeg: null,              // 'worklet' | 'scriptprocessor'
  tonFehler: null,           // Text fuer die Fusszeile, wenn kein Ton geht
  hatSpektrumstrom: false,   // Server liefert fertige Bins
  // Zuletzt angezeigter Sendezustand. Nicht die Wahrheit, sondern was
  // auf dem Schirm steht — damit die Zeile nur bei einer FLANKE neu
  // geschrieben wird und nicht sechzigmal je Sekunde.
  sendetGezeigt: false,
  rueckfall: false,          // wir rechnen selbst aus rohem I/Q
  iqRueckfall: null,
  audio: null, node: null,
};

/** Wie viele Hertz das Bild WIRKLICH zeigt.
 *
 *  Eine Stelle, nicht fuenf. Vorher rechnete jede Stelle fuer sich mit
 *  `state.spanneHz` — also mit unserem WUNSCH. Der Server kann davon
 *  abweichen: die Punktzahl ist eine Untergrenze fuer die Zahl der Bins
 *  (bei 373 Punkten und einer 2048er FFT wird aus 6 kHz knapp 8,8 kHz), und
 *  ohne bekannte Abtastrate beschneidet er gar nicht. Dann sitzen
 *  Abstimmstrich, Durchlassband und der Wasserfallversatz daneben, ohne dass
 *  irgendwo etwas davon steht.
 *
 *  Seit `spectrum_span` sagt er es. Reihenfolge: gemeldete Spanne, sonst
 *  volle Breite (I/Q-Rate), sonst unser Wunsch, sonst der Rueckfall.
 */
/** Mitte des gezeigten Bildes: dds: vom Server, sonst die Abstimmfrequenz.
 *  Runde 55 (2026-12-04): eine Stelle fuer alle, die Frequenz und Lage
 *  ineinander umrechnen. Skala, Durchlass und Strich rechneten schon mit
 *  dds:, Spots, FT8-Marke, Klick-Abstimmen und der Strich beim Wischen mit
 *  der Abstimmfrequenz -- bei Longpath gleich, an der Flex nicht (ihre Mitte
 *  steht, siehe mitteVerfolgen): dort standen die Rufzeichen neben ihrer
 *  Frequenz auf der Skala, und ein Klick landete daneben. */
function bildMitteHz() {
  const d = link.st.dds ? link.st.dds[state.trx] : null;
  if (d) { return d; }
  const v = link.st.vfo[state.trx];
  return v ? v[0] : null;
}

function bildSpanneHz(rueckfall) {
  const gemeldet = link.st.spektrumSpanneHz;
  if (gemeldet > 0) { return gemeldet; }
  if (gemeldet === 0) { return link.st.iqRate || rueckfall || 0; }
  if (state.spanneHz > 0) { return state.spanneHz; }
  return link.st.iqRate || rueckfall || 0;
}

// ── Kopplung ────────────────────────────────────────────────────────────────
//
// Die Seite weiss, woher sie geladen wurde — und Longpath laeuft auf
// genau diesem Rechner. Die Adresse muss also niemand eintippen.
//
// Das war bis zum 2026-10-01 anders, und es hat einen Abend gekostet: Auf
// dem Telefon stand noch eine alte IP aus einem anderen Netz, und die
// Seite meldete nur "keine Antwort". Ein Rechnername aus dem Heimnetz
// (`...local`) ueberlebt jeden Netzwechsel; eine IP tut das nicht.
//
// Faellt der Name weg (Seite per file:// geoeffnet), bleibt das Feld leer
// und das Kopplungsblatt fragt wie bisher.
function eigenerHost() {
  const h = location.hostname;
  if (!h || h === 'localhost' || h === '127.0.0.1') { return ''; }
  // Kommt die Seite vom Vermittler, ist dieser Rechner NICHT Longpath. Wer
  // ihn trotzdem als "eigenen Rechner" nimmt, schwenkt nach fuenf Sekunden
  // von der Fernverbindung auf rv.longpath.at:50001 um und reisst sie damit
  // mitten im Aufbau ab (am 2026-11-21 so gemessen: clientLeft nach 4 s).
  if (dienstVomOrt()) { return ''; }
  return h;
}

/** Derselbe Rechner, Longpaths Port.
 *
 *  Es gibt nur diese eine Adresse — auch wenn die Bruecke laeuft: die
 *  belegt dieselbe Portnummer auf der Netzadresse, waehrend Longpath
 *  127.0.0.1 haelt. Darum muss hier nichts probiert und nichts
 *  unterschieden werden. */
const PORT_TCI = 50001;

const gespeichert = () => { try { return localStorage.getItem('handfunke.adresse') || ''; } catch (e) { return ''; } };
const merken = (v) => { try { localStorage.setItem('handfunke.adresse', v); } catch (e) {} };
// Das Token wird nur gebraucht, wenn Longpath ins Netz gebunden ist; auf
// demselben Rechner (Loopback) verlangt der Server keines.
const tokenLesen  = () => { try { return localStorage.getItem('handfunke.token') || ''; } catch (e) { return ''; } };
const tokenMerken = (v) => { try { localStorage.setItem('handfunke.token', v); } catch (e) {} };

// ── Von draussen ───────────────────────────────────────────────────────────
//
// Im eigenen Netz steht im Adressfeld ein Rechner. Von unterwegs steht
// dort die Stations-Id: 26 Zeichen aus a-z und 2-7, die Longpath im
// Kopplungsblatt zeigt. Sie ist keine Adresse -- die Station ist darunter
// erreichbar, wo auch immer sie gerade steht.
//
// Der Vermittlungsdienst ist eine Einstellung und keine Eingabe: er
// aendert sich nie, die Id auch nicht. Wer beides zugleich angeben will,
// schreibt `dienst#id`.
// Kommt die Seite selbst von einem Rendezvous-Server, ist der Dienst
// genau dort -- dann muss niemand etwas eintippen ausser der Id.
//
// Das ist der Fall, auf den der ganze Weg hinauslaeuft: der Server
// liefert die Seite mit aus (siehe fernzugriff/SERVER.md). Damit faellt
// dreierlei zusammen -- von draussen erreichbar, sicherer Kontext (und
// damit Mikrofon, AudioWorklet und der Opus-Dekoder), und keine
// Einstellung, die man vergessen kann.
//
// Nur ueber https, und nicht auf einer privaten Adresse: eine Seite von
// 172.30.30.x oder localhost ist der Rechner im Shack, nicht der
// Vermittler.
const PRIVAT = /^(localhost$|127\.|10\.|192\.168\.|172\.(1[6-9]|2\d|3[01])\.|\[?::1\]?$)/;

function dienstVomOrt() {
  if (location.protocol !== 'https:') { return ''; }
  if (PRIVAT.test(location.hostname)) { return ''; }
  return 'wss://' + location.host + '/';
}

const DIENST_VORGABE = '';
const dienstLesen = () => {
  const vomOrt = dienstVomOrt();
  if (vomOrt) { return vomOrt; }
  try { return localStorage.getItem('handfunke.dienst') || DIENST_VORGABE; }
  catch (e) { return DIENST_VORGABE; }
};
const dienstMerken = (v) => {
  try { localStorage.setItem('handfunke.dienst', v); } catch (e) {}
};

const IST_STATION_ID = /^[a-z2-7]{26}$/;

/**
 * Zerlegt eine Eingabe, die eine Stations-Id enthaelt.
 *
 * Gibt `null` zurueck, wenn gar keine Id darin steckt (dann ist es eine
 * gewoehnliche Adresse), sonst `{adresse}` oder `{fehler}`. Beides zu
 * trennen ist noetig, weil eine Id ohne Dienst ein Fehler ist und nicht
 * still als Rechnername weiterlaufen darf.
 */
function fernadresse(eingabe) {
  let dienst = '', ident = '';
  const raute = eingabe.lastIndexOf('#');
  if (raute >= 0) {
    dienst = eingabe.slice(0, raute).trim();
    ident = eingabe.slice(raute + 1).trim();
  } else if (IST_STATION_ID.test(eingabe)) {
    dienst = dienstLesen();
    ident = eingabe;
  }
  if (!IST_STATION_ID.test(ident)) { return null; }
  if (!dienst) {
    return { fehler: 'Fuer den Zugang von draussen fehlt der Vermittlungsdienst. '
      + 'Einmal als dienst#id eingeben, dann merkt die Seite ihn sich. '
      + '(Kommt die Seite vom Vermittler selbst, entfaellt das.)' };
  }
  if (!/^wss?:\/\//.test(dienst)) { dienst = 'wss://' + dienst; }
  dienstMerken(dienst);
  return { adresse: 'fern:' + dienst + '#' + ident };
}

function starten(adresse) {
  const roh = adresse.trim();
  const fern = fernadresse(roh);
  if (fern) {
    if (fern.fehler) { $('fehler').textContent = fern.fehler; return; }
    merken(roh);
    $('fehler').textContent = '';
    $('koppeln').classList.remove('an');
    link.connect(fern.adresse);
    return;
  }
  const a = roh.replace(/^wss?:\/\//, '');
  if (!a) { $('fehler').textContent = 'Bitte eine Adresse eingeben.'; return; }
  const mitPort = /:\d+$/.test(a) ? a : a + ':50001';
  merken(mitPort);
  state.token = ($('token').value || '').trim().toUpperCase();
  tokenMerken(state.token);
  $('fehler').textContent = '';
  $('koppeln').classList.remove('an');
  // Das Schema folgt dem der Seite, es wird nicht gewaehlt. Eine
  // https-Seite DARF kein ws:// oeffnen — der Browser sperrt das als
  // gemischten Inhalt, ohne dass die Seite davon etwas mitbekommt, und
  // der Fehler sieht aus wie "das Funkgeraet antwortet nicht".
  // Umgekehrt scheitert wss:// an einer Bruecke ohne Zertifikat. Beides
  // ist keine Entscheidung, die der Bediener treffen soll.
  const schema = (location.protocol === 'https:') ? 'wss://' : 'ws://';
  link.connect(schema + mitPort);
}

// ── Raumbild statt Wasserfall ─────────────────────────────────────────────
//
// Dieselbe Ansicht, die Longpath am Mac hat (`src/gui/DssRenderer.cpp`):
// gestaffelte Zeilen statt einer rollenden Flaeche. Sie ersetzt den
// Wasserfall im unteren Feld; die Kurve darueber bleibt, wie sie ist --
// das war Variante C der Entwurfsblaetter.
//
// Die Farben kommen aus derselben Rampe wie der Wasserfall. Zwei
// Farbquellen fuer dieselbe Groesse waeren die sicherste Art, sie
// auseinanderlaufen zu lassen.
let raumbild = null;          // erst beim ersten Einschalten geladen
const raumAn = () => { try { return localStorage.getItem('handfunke.raumbild') === '1'; }
                       catch (e) { return false; } };
const raumMerken = (v) => { try { localStorage.setItem('handfunke.raumbild', v ? '1' : '0'); }
                            catch (e) {} };
let raumZeigen = raumAn();

async function raumbildHolen() {
  if (raumbild) { return raumbild; }
  const { Raumbild } = await import('./raumbild.js');
  raumbild = new Raumbild();
  return raumbild;
}

async function raumUmschalten() {
  raumZeigen = !raumZeigen;
  raumMerken(raumZeigen);
  $('raumknopf').classList.toggle('an', raumZeigen);
  if (raumZeigen) {
    await raumbildHolen();
  } else {
    // Beim Zurueckschalten die Flaeche leeren: sonst steht das letzte
    // Raumbild unter dem anlaufenden Wasserfall.
    wfCtx.clearRect(0, 0, wf.width, wf.height);
    wfLeer = true;
  }
  wfDreck = true;
  zeichneBild();
}

$('raumknopf').addEventListener('click', (e) => {
  e.preventDefault();
  e.stopPropagation();
  raumUmschalten();
}, { passive: false });
// Die Abstimmgeste liegt darunter -- die Beruehrung darf sie nicht erreichen.
$('raumknopf').addEventListener('touchstart', (e) => e.stopPropagation(), { passive: true });

if (raumZeigen) {
  $('raumknopf').classList.add('an');
  raumbildHolen();
}

// ── Koppeln mit einem Tipp ────────────────────────────────────────────────
//
// Fuer den Zugang von draussen muss dieses Telefon einmal bei der
// Station angemeldet sein. Frueher hiess das: 122 Zeichen Schluessel
// abtippen. Jetzt oeffnet die Station ein Fenster (`fuehren.py
// --koppeln-offen`), und waehrend es offen ist, genuegt dieser Knopf.
//
// Der Knopf zeigt sich nur, wenn wirklich ein Fenster offen ist --
// sonst waere er die meiste Zeit ein Knopf, der nichts tut.
const KOPPEL_PORT = 8790;

function koppelstelle() {
  // Dieselbe Maschine wie die Seite, eigener Port.
  const host = location.hostname || '127.0.0.1';
  return `${location.protocol}//${host}:${KOPPEL_PORT}/koppeln`;
}

async function koppelLage() {
  try {
    const a = await fetch(koppelstelle(), {
      method: 'POST', body: '{}', signal: AbortSignal.timeout(2500),
    });
    return await a.json();
  } catch (e) { return null; }
}

async function koppelnTippen() {
  const m = $('koppelmeldung');
  // WebCrypto braucht einen sicheren Kontext. Ohne ihn gibt es keinen
  // Geraeteschluessel und damit keinen Fernzugriff — das hier zu
  // verschweigen hiesse, den Bediener raten zu lassen, warum nichts
  // passiert.
  if (!window.isSecureContext || !window.crypto?.subtle) {
    m.style.color = 'var(--warn)';
    m.textContent = 'Dafür muss die Seite über https kommen. '
      + 'Über http fehlt dem Telefon der Schlüsselspeicher.';
    return;
  }
  m.style.color = 'var(--text3)';
  m.textContent = 'koppelt …';
  try {
    const { geraeteschluessel } = await import('./fernzugriff.js');
    const ich = await geraeteschluessel();
    const a = await fetch(koppelstelle(), {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({
        schluessel: ich.schluesselText,
        name: 'Telefon',
        art: 'phone',
      }),
      signal: AbortSignal.timeout(5000),
    });
    const e = await a.json();
    if (e.ok) {
      m.style.color = 'var(--ok, var(--text3))';
      m.textContent = 'Gekoppelt. Von draußen genügt jetzt die Stations-Id.';
      $('koppelknopf').style.display = 'none';
    } else {
      m.style.color = 'var(--warn)';
      m.textContent = e.grund || 'Das hat nicht geklappt.';
    }
  } catch (e) {
    m.style.color = 'var(--warn)';
    m.textContent = 'Die Station antwortet nicht. Läuft dort ein Koppelfenster?';
  }
}

$('koppelknopf').addEventListener('click', koppelnTippen);

// Den Schluessel dieses Telefons zeigen, damit er von Hand an die Station
// gehen kann. Er ist oeffentlich (der Teil, der zur Station gehoert) -- der
// private Teil verlaesst das Telefon nie. Nur in einem sicheren Kontext, nur
// wenn die Seite von einem Vermittler kommt (dort geht der Tipp-Weg nicht).
if (window.isSecureContext && window.crypto?.subtle && dienstVomOrt()) {
  $('schluesselknopf').style.display = '';
}
$('schluesselknopf').addEventListener('click', async () => {
  const t = $('schluesseltext');
  try {
    const { geraeteschluessel } = await import('./fernzugriff.js');
    t.value = (await geraeteschluessel()).schluesselText;
    t.style.display = '';
    t.focus(); t.select();
    try { await navigator.clipboard.writeText(t.value); } catch (e) {}
  } catch (e) {
    $('koppelmeldung').style.color = 'var(--warn)';
    $('koppelmeldung').textContent = 'Der Schlüssel ließ sich nicht erzeugen.';
  }
});

// Einmal beim Laden nachsehen, ob gerade ein Fenster offen ist.
koppelLage().then((l) => {
  if (l && l.offen) {
    $('koppelknopf').style.display = '';
    $('koppelmeldung').textContent =
        `Die Station nimmt dieses Telefon auf (noch ${l.rest} s).`;
  }
});

$('verbinden').addEventListener('click', () => { blattVonHand = false; starten($('adresse').value); });
$('adresse').addEventListener('keydown', (e) => { if (e.key === 'Enter') starten($('adresse').value); });
$('adresse').value = gespeichert() || (eigenerHost() ? eigenerHost() + ':' + PORT_TCI : '');
$('token').value = tokenLesen();

/** Verbindet ohne Eingabe mit dem Rechner, von dem die Seite kam. */
function verbindeSelbst() {
  const host = eigenerHost();
  if (!host) { return false; }
  starten(host + ':' + PORT_TCI);
  return true;
}

// Beim Start: eine gemerkte Adresse hat Vorrang — der Operator hat sie
// bewusst gesetzt. ABER sie kann veraltet sein: eine IP aus einem anderen
// Netz steht nach einem Netzwechsel still im Weg, und die Seite meldete
// bisher nur "keine Antwort" (am 2026-10-01 genau so passiert, mit einer
// 192.168er-Adresse auf dem Telefon, waehrend der Mac im 172.30.30er hing).
//
// Darum: gemerkte Adresse zuerst, aber wenn sie binnen fuenf Sekunden
// nicht zu Longpath fuehrt, still auf den eigenen Rechner umschwenken —
// den, von dem diese Seite kam. Der kann gar nicht falsch sein.
if (gespeichert()) {
  starten(gespeichert());
  const gemerkt = gespeichert();
  const eigen = eigenerHost() ? eigenerHost() + ':' + PORT_TCI : '';
  if (eigen && eigen !== gemerkt) {
    let fertig = false;
    const merkeErfolg = () => { fertig = true; };
    link.addEventListener('ready', merkeErfolg, { once: true });
    setTimeout(() => {
      if (fertig) { return; }
      link.removeEventListener('ready', merkeErfolg);
      starten(eigen);
    }, 5000);
  }
} else {
  verbindeSelbst();
}

// ── Anzeige ─────────────────────────────────────────────────────────────────
function hzText(hz) {
  if (!hz) return ['—', '', ''];
  const s = String(Math.round(hz)).padStart(9, '0');
  return [String(parseInt(s.slice(0, 3), 10)), '.' + s.slice(3, 6), '.' + s.slice(6, 9)];
}

function bandFuer(hz) {
  const b = BAENDER.find(b => hz >= b.von && hz <= b.bis);
  return b ? b.n + ' m' : '';
}

function modeArt(m) {
  const u = (m || '').toLowerCase();
  if (u.startsWith('cw')) return 'cw';
  if (u.startsWith('digl') || u.startsWith('digu') || u.startsWith('dig')) return 'digi';
  if (u === 'am' || u === 'sam' || u === 'fm' || u === 'nfm') return 'am';
  return 'ssb';
}

let letzterModus = '', letzteModi = '';

// AGC-Stufen mit eigener Pille (Wortlaut wie am Mac) und wie sie auf dem
// Draht heissen. Longpath kanonisiert med/medium zu "normal"
// (TciProtocol::handleAgcModeCommand).
const AGC_STUFEN = [['fast', 'Fast'], ['normal', 'Med'], ['slow', 'Slow']];
const AGC_ANDERE = { long: 'Long', off: 'Fixed', custom: 'Custom' };
// RadioModel::rxNrIndex — die Platznummer, die Longpath mitschickt.
const NR_NAMEN = ['NR1', 'NR2', 'NR3', 'NR4', 'DFNR', 'BNR', 'MNR', 'NNR'];
const nrZuletzt = [null, null];   // welche NR-Art beim Wiedereinschalten
function dspTippen(art) {
  const t = state.trx, s = link.st;
  const an = s[art][t];
  if (an === null) { return; }                 // Zustand unbekannt: nicht raten
  if (art === 'nr') {
    if (an) {
      if (s.nrIdx[t] !== null) { nrZuletzt[t] = s.nrIdx[t]; }
      link.send(`rx_nr_enable:${t},false`);
    } else if (nrZuletzt[t] >= 1 && nrZuletzt[t] <= 4) {
      // Dieselbe Art wieder einschalten. rx_nr_enable_ex nimmt nur 1..4 an
      // (TciProtocol::handleRxNrEnableExCommand); fuer alles andere bleibt
      // der einfache Befehl, und die Pille zeigt, was Longpath daraus macht.
      link.send(`rx_nr_enable_ex:${t},true,${nrZuletzt[t]}`);
    } else {
      link.send(`rx_nr_enable:${t},true`);
    }
    return;
  }
  const cmd = { nb: 'rx_nb_enable', anf: 'rx_anf_enable', sql: 'sql_enable',
               apf: 'rx_apf_enable', bin: 'rx_bin_enable' }[art];
  link.send(`${cmd}:${t},${an ? 'false' : 'true'}`);
}

// „…" am Telefon: klappt eine Pillenreihe auf alle Eintraege auf, ein
// zweiter Tipp (oder eine Wahl) klappt sie wieder zu.
const BREIT_MQ = window.matchMedia('(min-width: 900px)');
BREIT_MQ.addEventListener('change', () => { letzteModi = ''; $('bands').dataset.schl = ''; zeichneBedienung(); });
function mehrPille(offen, umschalten) {
  const el = document.createElement('div');
  el.className = 'chip more' + (offen ? ' offen' : '');
  el.textContent = offen ? '‹' : '…';
  el.setAttribute('aria-label', offen ? 'Weniger' : 'Alle');
  el.onclick = umschalten;
  return el;
}

// FT8 in der App selbst (2026-12-07): an der Flex-Bruecke kommt keine
// FT8-Liste von Longpath; dann dekodiert die Seite den Empfangston selbst.
const ft8Lokal = new Ft8Lokal({
  worker: () => new Worker(new URL('./ft8-arbeiter.js', import.meta.url), { type: 'module' }),
  beiFund: () => { if (typeof zeichneFt8 === 'function') { zeichneFt8(); } },
});
let letzterDigi = 'FT8';
// Wie Ft8Applet::folgeDerSkala: in DIGU die Art der Anrufstelle, auf der die
// Skala steht, sonst die zuletzt gedrückte; DIGL ist RTTY, dort nichts.
function ft8LokalStellen(s) {
  const m = (s.mode[state.trx] || '').toLowerCase();
  const hz = s.vfo[state.trx] ? s.vfo[state.trx][0] : 0;
  const art = m === 'digu' ? (['FT8', 'FT4', 'FT2'].find(d => stehtSchonDort(hz, d)) || letzterDigi) : '';
  ft8Lokal.stellen(art, hz);
}

// ── FT8 · FT4 · FT2 · RTTY wie in Longpath (2026-12-07) ─────────────────
// Reihenfolge der Betriebsarten wie CommandBar::buildModeGroup (m_allModes);
// „cw“ und „nfm“ sind die Namen, die andere Geräte (Flex) dafür schicken.
const MODUS_REIHE = ['lsb', 'usb', 'cwl', 'cw', 'cwu', 'am', 'sam', 'fm', 'nfm', 'digl', 'digu', 'dsb'];
const DIGI_PILLEN = ['FT8', 'FT4', 'FT2', 'RTTY'];
// Filter am Notebook (CommandBar::frontWidthsHz, Vorgabe ohne eigene Einstellung).
const FILTER_VORN = [2900, 3200, 3800];
// CommandBar::filterLabel.
function filterName(lo, hi) {
  const w = Math.abs(hi - lo);
  if (w >= 1000) { return (w % 1000 === 0 ? String(w / 1000) : (w / 1000).toFixed(1)) + 'k'; }
  return String(w);
}
// SliceModel::presetTable (Thetis console.cs) als [lo, hi, Name]. CW-Tonhoehe
// 600 Hz (kCwPitchDefaultHz), die App kennt die eingestellte nicht; „cw" der
// Flex liegt oben wie CWU. DIGU/DIGL um 1500/2210 Hz (Click-Tune-Versatz).
function filterVorgaben(modus) {
  const um = (m, paare) => paare.map(([b, n]) => [m - b, m + b, n]);
  const unten = (paare) => paare.map(([b, n]) => [-b, -100, n]);
  const oben = (paare) => paare.map(([b, n]) => [100, b, n]);
  const ssb = [[5100, '5.0k'], [4500, '4.4k'], [3900, '3.8k'], [3400, '3.3k'], [3000, '2.9k'],
               [2800, '2.7k'], [2500, '2.4k'], [2200, '2.1k'], [1900, '1.8k'], [1100, '1.0k']];
  const digi = [[1500, '3.0k'], [1250, '2.5k'], [1000, '2.0k'], [750, '1.5k'], [500, '1.0k'],
                [400, '800'], [300, '600'], [150, '300'], [75, '150'], [38, '75']];
  const cw = [[500, '1.0k'], [400, '800'], [300, '600'], [250, '500'], [200, '400'],
              [125, '250'], [75, '150'], [50, '100'], [25, '50'], [13, '25']];
  const am = [[10000, '20k'], [9000, '18k'], [8000, '16k'], [6000, '12k'], [5000, '10k'],
              [4500, '9.0k'], [4000, '8.0k'], [3500, '7.0k'], [3000, '6.0k'], [2500, '5.0k']];
  switch (modus) {
    case 'lsb': return unten(ssb);
    case 'usb': return oben(ssb);
    case 'digl': return um(-2210, digi);
    case 'digu': return um(1500, digi);
    case 'cwl': return um(-600, cw);
    case 'cwu': case 'cw': return um(600, cw);
    case 'am': case 'sam': return um(0, am);
    case 'dsb': return um(0, [[8000, '16k'], [6000, '12k'], [5000, '10k'], [4000, '8.0k'], [3300, '6.6k'],
                              [2600, '5.2k'], [2000, '4.0k'], [1550, '3.1k'], [1450, '2.9k'], [1200, '2.4k']]);
    case 'fm': case 'nfm': return um(0, [[8000, '16k'], [6000, '12k'], [4000, '8.0k']]);
    default: return [];
  }
}
// Bänder in Longpaths Reihenfolge (CommandBar::buildBandGroup, m_allBands).
const BAND_REIHE = ['160', '80', '60', '40', '20', '15', '30', '10', '6', '17', '12'];
// Anrufstellen aus src/core/DigiFrequenzen.cpp (kStellen, kFt2Weitere),
// Hz, 0 = keine. Spalten FT8, FT4, FT2.
const DIGI_STELLEN = {
  '160': [1840000, 0, 1843000],          '80': [3573000, 3575000, 3578000],
  '60': [5357000, 0, 5360000],           '40': [7074000, 7047500, 7052000],
  '30': [10136000, 10140000, 10144000],  '20': [14074000, 14080000, 14084000],
  '17': [18100000, 18104000, 18108000],  '15': [21074000, 21140000, 21144000],
  '12': [24915000, 24919000, 24923000],  '10': [28074000, 28180000, 28184000],
  '6': [50313000, 50318000, 50316000],   '2': [0, 0, 144177000],
};
const FT2_WEITERE = [3568000, 7062000, 70157000, 432177000, 1296177000];
const DIGI_SPALTE = { FT8: 0, FT4: 1, FT2: 2 };
// DigiFrequenzen::stehtSchonDort, Spielraum 500 Hz.
function stehtSchonDort(hz, modus) {
  if (!(hz > 0)) { return false; }
  const ziele = Object.values(DIGI_STELLEN).map(z => z[DIGI_SPALTE[modus]]);
  if (modus === 'FT2') { ziele.push(...FT2_WEITERE); }
  return ziele.some(z => z > 0 && Math.abs(hz - z) <= 500);
}
// CommandBar::aktualisiereDigiLampe. Einen Dekoder hat die App nicht,
// also gilt Longpaths Auskunft ohne Dekoder: DIGL = RTTY, in DIGU die
// Anrufstelle, auf der die Skala steht — nie schon bei DIGU allein.
function digiLampe(s) {
  const m = (s.mode[state.trx] || '').toLowerCase();
  if (m === 'digl') { return 'RTTY'; }
  if (m !== 'digu') { return ''; }
  const hz = s.vfo[state.trx] ? s.vfo[state.trx][0] : 0;
  return ['FT8', 'FT4', 'FT2'].find(d => stehtSchonDort(hz, d)) || '';
}
// MainWindow::aufDigiStellen / aufRttyStellen.
function digiDruecken(d) {
  const t = state.trx, s = link.st;
  const m = (s.mode[t] || '').toLowerCase();
  if (d === 'RTTY') {
    // DIGL, keine Anrufstelle. Den Durchlass rechnet Longpath aus Mark und
    // Shift (SliceModel::rttyDurchlass); die kennt die App nicht, also
    // bleibt das Filter, wie es ist.
    if (m !== 'digl') { link.send(`modulation:${t},digl`); }
    return;
  }
  letzterDigi = d;
  if (m !== 'digu') { link.send(`modulation:${t},digu`); }
  const hz = s.vfo[t] ? s.vfo[t][0] : 0;
  if (!stehtSchonDort(hz, d)) {
    const b = BAENDER.find(x => hz >= x.von && hz <= x.bis);
    const ziel = b && DIGI_STELLEN[b.n] ? DIGI_STELLEN[b.n][DIGI_SPALTE[d]] : 0;
    if (ziel > 0) { vfoSenden(ziel); }
  }
  const f = s.filter[t] || [];
  if (f[0] !== 200 || f[1] !== 3000) { link.send(`rx_filter_band:${t},200,3000`); }
  // Das FT8-Fenster aufklappen (wie ensureVisible am Mac).
  try { localStorage.setItem('handfunke.ft8offen', '1'); } catch (e) {}
  if (typeof zeichneFt8 === 'function') { zeichneFt8(); }
}
// Das „…" am Notebook: ein Menü mit den übrigen Betriebsarten wie am Mac.
function modusMenue(knopf, pillen) {
  pillenMenue(knopf, 'modes', pillen.map((p) => [p.textContent, () => p.click()]));
}
// Ein „…"-Menü im Stil von Longpaths QMenu: eintraege = [[Text, Tun], …].
function pillenMenue(knopf, von, eintraege) {
  const alt = document.querySelector('.modusMenue');
  if (alt) { alt.remove(); if (alt.dataset.von === von) { return; } }
  const menue = document.createElement('div');
  menue.className = 'modusMenue'; menue.dataset.von = von;
  for (const [text, tun] of eintraege) {
    const z = document.createElement('div');
    z.className = 'modusZeile';
    z.textContent = text;
    z.onclick = () => { menue.remove(); tun(); };
    menue.appendChild(z);
  }
  const r = knopf.getBoundingClientRect();
  menue.style.left = Math.round(r.left) + 'px';
  menue.style.top = Math.round(r.bottom + 4) + 'px';
  document.body.appendChild(menue);
  const zu = (e) => { if (!menue.contains(e.target)) { menue.remove(); document.removeEventListener('click', zu, true); } };
  setTimeout(() => document.addEventListener('click', zu, true), 0);
}

function zeichneBedienung() {
  const s = link.st;

  // Betriebsarten — die Liste kommt vom Server (modulations_list), nicht
  // von mir. Sonst zeigt die Seite Betriebsarten, die das Geraet nicht hat.
  // Am Telefon fuenf, „…" klappt alle auf (2026-11-29, vorher war „…" tot
  // und DIGU/FM/CW unerreichbar); am Notebook stehen immer alle da.
  const breit = BREIT_MQ.matches;
  const alleModi = s.modes.length ? s.modes : ['lsb','usb','cw','digu','am'];
  const modiOffen = breit || state.alleModi;
  // Zugeklappt muss die aktive Betriebsart sichtbar bleiben: liegt sie
  // hinter den ersten fuenf, nimmt sie den fuenften Platz.
  const aktivM = (s.mode[state.trx] || '').toLowerCase();
  let modi = modiOffen ? alleModi : alleModi.slice(0, 5);
  if (!modiOffen && aktivM && !modi.some(m => m.toLowerCase() === aktivM)) {
    const treffer = alleModi.find(m => m.toLowerCase() === aktivM);
    if (treffer) { modi = modi.slice(0, 4).concat(treffer); }
  }
  // Notebook/Tablet wie Longpath (CommandBar::buildModeGroup/buildDigiGroup,
  // 2026-12-07): oben drei Betriebsarten in Longpaths Reihenfolge und „…",
  // darunter FT8 FT4 FT2 RTTY. Die übrigen Betriebsarten bleiben als
  // versteckte Pillen in #modes: das „…"-Menü und die Mode-Auswahl im
  // Combined (desktop.js) tippen sie an, ein zweiter Weg entsteht nicht.
  let modiVorn = null;
  if (breit) {
    const rang = (m) => { const i = MODUS_REIHE.indexOf(m.toLowerCase()); return i < 0 ? 99 : i; };
    // SPEC und DRM bleiben draußen wie am Mac (m_allModes).
    const sortiert = alleModi.filter(m => !['drm', 'spec'].includes(m.toLowerCase()))
      .sort((a, b) => rang(a) - rang(b));
    modiVorn = sortiert.slice(0, 3);
    // Wie am Mac: der eingeschaltete Modus tritt an die dritte Stelle,
    // sonst wäre er unmodiVornbar und die Leiste würde lügen.
    const aktiv = sortiert.find(m => m.toLowerCase() === aktivM);
    if (aktiv && !modiVorn.includes(aktiv)) { modiVorn[2] = aktiv; }
    modi = sortiert;
  }
  ft8LokalStellen(s);
  const digiAn = breit ? digiLampe(s) : '';
  const modiSchl = modi.join(',') + '|' + s.mode[state.trx] + '|' + modiOffen + breit + '|' + digiAn;
  if (modiSchl !== letzteModi) {
    letzteModi = modiSchl;
    $('modes').innerHTML = '';
    $('modes').classList.toggle('alle', modiOffen && !breit);
    const pille = (m) => {
      const el = document.createElement('div');
      el.className = 'chip' + (m.toLowerCase() === (s.mode[state.trx] || '').toLowerCase() ? ' on' : '');
      el.textContent = m.toUpperCase();
      el.onclick = () => {
        link.send(`modulation:${state.trx},${m.toLowerCase()}`);
        if (state.alleModi) { state.alleModi = false; letzteModi = ''; zeichneBedienung(); }
      };
      return el;
    };
    if (breit) {
      const versteckt = [];
      modiVorn.forEach(m => $('modes').appendChild(pille(m)));
      modi.filter(m => !modiVorn.includes(m)).forEach(m => {
        const el = pille(m); el.classList.add('verdeckt'); versteckt.push(el);
      });
      const mehr = document.createElement('div');
      mehr.className = 'chip mehrModi';
      mehr.textContent = '…';
      mehr.setAttribute('aria-label', 'Weitere Betriebsarten');
      mehr.onclick = (e) => { e.stopPropagation(); modusMenue(mehr, versteckt); };
      $('modes').appendChild(mehr);
      for (const d of DIGI_PILLEN) {
        const el = document.createElement('div');
        el.className = 'chip digi' + (d === digiAn ? ' on' : '');
        el.textContent = d;
        el.onclick = () => digiDruecken(d);
        $('modes').appendChild(el);
      }
      versteckt.forEach(el => $('modes').appendChild(el));
    } else {
      modi.forEach(m => $('modes').appendChild(pille(m)));
    }
    if (!breit && alleModi.length > 5) {
      $('modes').appendChild(mehrPille(state.alleModi, () => {
        state.alleModi = !state.alleModi; letzteModi = ''; zeichneBedienung();
      }));
    }
  }

  // Baender — am Telefon fuenf um das aktuelle herum, damit der Daumen
  // nicht sucht; „…" klappt alle auf. Am Notebook stehen immer alle da.
  const hz = s.vfo[state.trx][0];
  const idx = Math.max(0, BAENDER.findIndex(b => hz >= b.von && hz <= b.bis));
  const baenderOffen = breit || state.alleBaender;
  const von = Math.min(Math.max(0, idx - 2), BAENDER.length - 5);
  let sicht = baenderOffen ? BAENDER : BAENDER.slice(von, von + 5);
  // Notebook wie CommandBar::buildBandGroup (2026-12-07): fünf vorne in
  // Longpaths Reihenfolge (160 80 60 / 40 20), der Rest hinter „…"; das
  // eingestellte Band tritt an die fünfte Stelle.
  let baenderMehr = [];
  if (breit) {
    const reihe = BAND_REIHE.map((n) => BAENDER.find((b) => b.n === n)).filter(Boolean);
    sicht = reihe.slice(0, 5);
    const aktiv = BAENDER.find((b) => hz >= b.von && hz <= b.bis);
    if (aktiv && !sicht.includes(aktiv)) { sicht[4] = aktiv; }
    baenderMehr = reihe.filter((b) => !sicht.includes(b));
  }
  const bandSchl = sicht.map(b => b.n).join(',') + '|' + idx + '|' + baenderOffen + breit;
  if (bandSchl !== $('bands').dataset.schl) {
    $('bands').dataset.schl = bandSchl;
    $('bands').innerHTML = '';
    $('bands').classList.toggle('alle', baenderOffen && !breit);
    sicht.forEach(b => {
      const el = document.createElement('div');
      el.className = 'chip' + (hz >= b.von && hz <= b.bis ? ' on' : '');
      // Breit wie Longpath mit Einheit („160m"); am Telefon fehlt der Platz.
      el.textContent = breit ? b.n + 'm' : b.n;
      el.onclick = () => { if (!bandDruecken(b)) { return; }
        if (state.alleBaender) { state.alleBaender = false; $('bands').dataset.schl = ''; zeichneBedienung(); } };
      $('bands').appendChild(el);
    });
    if (breit) {
      const mehr = document.createElement('div');
      mehr.className = 'chip mehrBand';
      mehr.textContent = '…';
      mehr.setAttribute('aria-label', 'Weitere Bänder');
      mehr.onclick = (e) => {
        e.stopPropagation();
        pillenMenue(mehr, 'bands', baenderMehr.map((b) => [b.n + 'm', () => bandDruecken(b)]));
      };
      $('bands').appendChild(mehr);
    }
    if (!breit) {
      $('bands').appendChild(mehrPille(state.alleBaender, () => {
        state.alleBaender = !state.alleBaender; $('bands').dataset.schl = ''; zeichneBedienung();
      }));
    }
  }

  // Filter — die Breiten haengen an der Betriebsart.
  const art = modeArt(s.mode[state.trx]);
  const breite = Math.abs((s.filter[state.trx][1] || 0) - (s.filter[state.trx][0] || 0));
  const fKanten = s.filter[state.trx] || [0, 0];
  const fSchl = art + '|' + breite + (breit ? '|' + s.mode[state.trx] + '|' + fKanten.join(',') : '');
  if (breit && fSchl !== $('filters').dataset.schl) {
    // Notebook wie CommandBar::buildFilterGroup (2026-12-07): drei feste
    // Breiten um die Mitte des laufenden Filters (frontWidthsHz, Vorgabe
    // 2900/3200/3800), der laufende Filter mit seinem Namen an der dritten
    // Stelle, wenn er keiner der drei ist, und „…" mit den Vorgaben der
    // Betriebsart (SliceModel::presetTable).
    $('filters').dataset.schl = fSchl;
    $('filters').innerHTML = '';
    const [lo, hi] = fKanten;
    const mitte = (lo + hi) / 2;
    const modus = (s.mode[state.trx] || '').toLowerCase();
    const vorgaben = filterVorgaben(modus);
    const laufend = (vorgaben.find(([l, h]) => l === lo && h === hi) || [0, 0, filterName(lo, hi)])[2];
    const pillen = FILTER_VORN.map((w) => {
      const l = Math.round(mitte - w / 2), h = Math.round(mitte + w / 2);
      return [l, h, filterName(l, h)];
    });
    if (breite > 0 && !pillen.some((p) => p[2] === laufend)) { pillen[pillen.length - 1] = [lo, hi, laufend]; }
    const setzen = (l, h) => link.send(`rx_filter_band:${state.trx},${l},${h}`);
    for (const [l, h, name] of pillen) {
      const el = document.createElement('div');
      el.className = 'chip' + (breite > 0 && name === laufend ? ' on' : '');
      el.textContent = name;
      el.onclick = () => setzen(l, h);
      $('filters').appendChild(el);
    }
    const mehr = document.createElement('div');
    mehr.className = 'chip mehrFilter';
    mehr.textContent = '…';
    mehr.setAttribute('aria-label', 'Alle Breiten');
    mehr.onclick = (e) => {
      e.stopPropagation();
      pillenMenue(mehr, 'filters', vorgaben.map(([l, h, name]) => [name, () => setzen(l, h)]));
    };
    $('filters').appendChild(mehr);
  } else if (!breit && fSchl !== $('filters').dataset.schl) {
    $('filters').dataset.schl = fSchl;
    $('filters').innerHTML = '';
    FILTER[art].forEach(([w, name]) => {
      const el = document.createElement('div');
      el.className = 'chip' + (Math.abs(breite - w) < 60 ? ' on' : '');
      el.textContent = name;
      el.onclick = () => {
        // CW liegt um den Tonversatz, Sprache ab 100 Hz — wie am Pult.
        const lo = art === 'cw' ? Math.round(-w / 2) : 100;
        const hi = art === 'cw' ? Math.round(w / 2) : 100 + w;
        link.send(`rx_filter_band:${state.trx},${lo},${hi}`);
      };
      $('filters').appendChild(el);
    });
    // Kein „…" mehr: weitere Breiten kennt die Seite nicht, und eine Pille,
    // die nichts tut, war genau der Fehler (2026-11-29). Feiner geht es
    // mit den Filterkanten im Panadapter.
  }

  // Aufbereitung und AGC (2026-11-25) — Pillen wie am Mac: an = orange
  // gefuellt, dazu der Wert (NR-Art, Squelch-Schwelle). Bis hierher schaltete
  // die Seite die Pillen selbst um, weil "der Server nicht jeden bestaetigt".
  // Er tut es doch: alle vier kommen im Init-Burst und als Gegenmeldung
  // (TciServer: activeNrChanged, rx_nb_enable, sql_enable ...). Also zeigt
  // die Pille jetzt, was Longpath sagt, nicht was zuletzt getippt wurde.
  if (!$('dsp').dataset.fertig) {
    $('dsp').dataset.fertig = '1';
    // apf/bin stehen nicht in der Leiste (stil.css), nur im Combined.
    for (const art of ['nb', 'nr', 'anf', 'sql', 'apf', 'bin']) {
      const el = document.createElement('div');
      el.className = 'chip'; el.dataset.art = art;
      el.innerHTML = '<span class="pName"></span><span class="pWert"></span>';
      el.querySelector('.pName').textContent = art.toUpperCase();
      el.onclick = () => { if (el.dataset.lang) { delete el.dataset.lang; return; } dspTippen(art); };
      if (art === 'sql') { langDruecken(el, () => reglerOeffnen('sql')); }
      $('dsp').appendChild(el);
    }
    for (const [m, t] of AGC_STUFEN) {
      const el = document.createElement('div');
      el.className = 'chip'; el.dataset.agc = m; el.textContent = t;
      el.onclick = () => link.send(`agc_mode:${state.trx},${m}`);
      $('agc').appendChild(el);
    }
  }
  {
    const t = state.trx;
    for (const el of $('dsp').children) {
      const art = el.dataset.art;
      const an = s[art] ? s[art][t] === true : false;
      el.classList.toggle('on', an);
      const unbekannt = !s[art] || s[art][t] === null;
      if ((el.dataset.unbekannt === '1') !== unbekannt) { el.dataset.unbekannt = unbekannt ? '1' : ''; }
      let w = '';
      if (art === 'nr' && an && s.nrIdx[t] !== null) { w = NR_NAMEN[s.nrIdx[t]] || ''; }
      if (art === 'sql' && s.sqlDb[t] !== null) { w = String(Math.round(s.sqlDb[t])).replace('-', '\u2212'); }
      const pw = el.querySelector('.pWert');
      if (pw.textContent !== w) { pw.textContent = w; }
    }
    const m = s.agcMode[t];
    for (const el of $('agc').children) { el.classList.toggle('on', el.dataset.agc === m); }
    // Steht die AGC auf einer Stufe ohne eigene Pille (Long, Off, Custom),
    // sagt es die Ueberschrift — sonst saehe es aus, als sei keine gewaehlt.
    const fremd = m && !AGC_STUFEN.some(([k]) => k === m) ? (AGC_ANDERE[m] || m.toUpperCase()) : '';
    // Dieselbe Groesse wie der Regler (reglerBereich): AGC-T-Schwelle,
    // wenn Longpath sie meldet, sonst agc_gain.
    const gain = Number.isFinite(s.agcT) ? s.agcT : s.agcGain[t];
    const kopf = (fremd ? fremd + ' \u00b7 ' : '') + (gain !== null && gain !== undefined ? 'T ' + gain : '');
    if ($('agcWert').textContent !== kopf) { $('agcWert').textContent = kopf; }
  }

  // Sendeleistung — der Regler, der bis PR #145 wirkungslos war.
  if (s.drive !== null) {
    $('pwrFill').style.width = s.drive + '%';
    $('pwrKnob').style.left  = s.drive + '%';
    $('pwrVal').textContent  = s.drive + ' %';
  }
  $('afFill').style.width = state.afPct + '%';
  $('afKnob').style.left  = state.afPct + '%';
  $('afVal').textContent  = state.afPct + (document.body.classList.contains('nb') ? '' : ' %');
}

function zeichneKopf() {
  const s = link.st;
  const verbunden = link.ws && link.ws.readyState === 1;
  // Dieselbe Lebendigkeitspruefung wie in der Fusszeile: nicht der Socket
  // entscheidet, ob es laeuft, sondern ob Daten kommen.
  const totStill = link.ready && link.letzteDaten
                 && (performance.now() - link.letzteDaten > 3000);
  $('led').className = 'dot' + (!verbunden ? ' off'
                              : (link.ready && !totStill) ? '' : ' wait');
  // Das `device:`-Feld des Init-Bursts ist NICHT das Funkgeraet, sondern
  // Longpaths Tarnkappe: der TCI-Server gibt sich als SunSDR2PRO aus, weil
  // WSJT-X und Hamlib TCI-Audio nur freischalten, wenn der Server sich so
  // meldet (TciEmulateSunSDR2Pro, am Pruefstand 2026-05-11 bestaetigt).
  // Hier ungefiltert angezeigt hat es am 2026-10-01 genau das angerichtet,
  // was es anrichten muss — Betreiber: "ist komischerweise mit sunsdr
  // verbunden … sollte aber mit avelina". Also nur zeigen, was stimmt:
  // die Handfunke spricht mit Longpath. Welches Geraet dort haengt, sagt
  // TCI nicht, und Raten waere schlimmer als Schweigen.
  $('station').textContent = verbunden ? 'LONGPATH' : 'NICHT VERBUNDEN';

  // Wie breit das Bild gerade ist. Ohne diese Angabe weiss man beim Kneifen
  // nicht, wo man gelandet ist — und auch nicht, wie fein die Abstimmung
  // gerade greift (das Raster haengt an der Spanne).
  // ── Der Abstimmstrich gehoert dorthin, wo die Frequenz ist ──────────────
  //
  // Bis 2026-10-01 stand er fest bei 50 % (stil.css, .cursor). Damit zeigte
  // er beim Abstimmen keine Bewegung — der Betreiber: "beim wischen nach
  // rechts und links ändert sich nur die frequenz". Genau so war es: die
  // Zahl lief, das Bild stand, und der Strich blieb stur in der Mitte.
  //
  // Die Bildmitte ist die DDC-Frequenz (dds), nicht die abgestimmte (vfo).
  // Beide fallen nur zusammen, solange nicht innerhalb der DDC-Breite
  // abgestimmt wird. Der Abstand zwischen ihnen, geteilt durch die gezeigte
  // Spanne, ist die Stelle im Bild.
  // ── Der Durchlass als Flaeche ──────────────────────────────────────────
  //
  // Betreiber 2026-10-02: "man sollte die bandbreite nun auch nicht nur als
  // strich sehen". Der Strich sagt, worauf abgestimmt ist; das Band sagt,
  // was davon zu hoeren ist — und ob ein Signal ueberhaupt hineinfaellt.
  //
  // Die Grenzen kommen als Versatz zur abgestimmten Frequenz (rx_filter_band).
  // Bei den unteren Seitenbaendern meldet der Server sie teils positiv; dann
  // liegt der Durchlass in Wahrheit UNTER dem Traeger und muss gespiegelt
  // werden, sonst zeigt das Band auf die falsche Seite.
  {
    const bd = $('durchlass');
    const f  = link.st.filter[state.trx] || [];
    const m  = (link.st.mode[state.trx] || '').toLowerCase();
    const mitteD = link.st.dds[state.trx];
    const vfoD   = link.st.vfo[state.trx] ? link.st.vfo[state.trx][0] : null;
    const spanneD = bildSpanneHz(0);
    let lo1 = f[0], hi1 = f[1];
    if (bd && mitteD && vfoD && spanneD > 0 &&
        Number.isFinite(lo1) && Number.isFinite(hi1) && hi1 !== lo1) {
      if (lo1 > hi1) { const t = lo1; lo1 = hi1; hi1 = t; }
      const unten = m === 'lsb' || m === 'cwl' || m === 'digl';
      if (unten && lo1 >= 0 && hi1 >= 0) { const a = -hi1; hi1 = -lo1; lo1 = a; }
      const pA = 50 + ((vfoD + lo1 - mitteD) / spanneD) * 100;
      const pB = 50 + ((vfoD + hi1 - mitteD) / spanneD) * 100;
      // Runde 54: Prozent der ACHSE, auf das Feld umgerechnet (am Notebook
      // endet die Achse 36 px vor dem rechten Rand).
      const kA = achseAnteil();
      const links  = Math.max(0, Math.min(100, Math.min(pA, pB))) * kA;
      const rechts = Math.max(0, Math.min(100, Math.max(pA, pB))) * kA;
      // drawVfoMarker: die Mittellinie wird 1 px schmal, wenn eine Kante
      // hoechstens 4 px daneben liegt (bei SSB fast immer, 100 Hz Versatz).
      const cur = document.querySelector('.cursor'), bsc = $('scope').clientWidth;
      if (cur && bsc) {
        const pV = 50 + ((vfoD - mitteD) / spanneD) * 100;
        const nah = Math.min(Math.abs(pV - pA), Math.abs(pV - pB)) * kA * bsc / 100 <= 4;
        if (cur.classList.contains('schmal') !== nah) { cur.classList.toggle('schmal', nah); }
      }
      if (rechts - links >= 0.4) {
        bd.style.left  = links.toFixed(2) + '%';
        bd.style.width = (rechts - links).toFixed(2) + '%';
        bd.style.display = 'block';
      } else {
        // Schmaler als ein halbes Prozent: als Flaeche nicht mehr lesbar,
        // und ein Ein-Pixel-Band waere nur ein zweiter Strich neben dem
        // Abstimmstrich. Dann lieber nichts — weiter hineinzoomen hilft.
        bd.style.display = 'none';
      }
    } else if (bd) {
      bd.style.display = 'none';
    }
  }

  {
    const c = document.querySelector('.cursor');
    if (c) {
      // Waehrend des Haltens zeigt der Strich, wohin der Finger faehrt.
      //
      // Hier stand am Ende ein `return` -- es verliess die GANZE Funktion,
      // und alles darunter (Frequenzzahl, Band, Spanne) stand beim Wischen
      // still, bis der Finger losliess (gemessen 2026-11-30).
      if (state.bildHalten) {
        const b = $('scope').getBoundingClientRect().width || 1;
        // Dieselbe Richtung wie die Frequenz oben: der Zeiger folgt dem Finger.
        // Runde 55: vom Ausgangspunkt des Strichs aus, nicht von der Mitte --
        // an der Flex steht der Strich selten in der Mitte (dds: != vfo).
        // Die Mitte vom AUFSETZEN: Longpath fuehrt dds: beim Wischen nach,
        // das Bild steht aber (bildHalten).
        const kA = achseAnteil(), mH = wischMitteHz, spH = bildSpanneHz(0);
        const start = (mH && spH > 0 && wischHz) ? 50 + (wischHz - mH) / spH * 100 : 50;
        // Notebook: an der GERASTETEN Zielfrequenz wie am Mac (die Marke
        // steht dort, wo abgestimmt wird) -- bei 1 kHz Schritt glitt der
        // Strich sonst zwischen den Rasten und sprang beim Loslassen.
        const anteil = (istNb() && mH && spH > 0 && state.wischZielHz)
          ? (50 + (state.wischZielHz - mH) / spH * 100) * kA
          : start * kA + (state.wischVersatzPx / b) * 100;
        c.style.left = Math.max(0, Math.min(100 * kA, anteil)).toFixed(2) + '%';
        c.style.opacity = '1';
      } else {
        const mitte = link.st.dds[state.trx];
        const vfo   = link.st.vfo[state.trx] ? link.st.vfo[state.trx][0] : null;
        const spanne = bildSpanneHz(0);
        if (mitte && vfo && spanne > 0) {
          // 0 % ist der linke Rand, 100 % der rechte; die Mitte ist 50 %.
          const anteil = 50 + ((vfo - mitte) / spanne) * 100;
          // Am Rand stehenbleiben statt aus dem Bild zu laufen: ausserhalb
          // waere er unsichtbar, und dann waere nicht zu sehen, dass die
          // Frequenz den Ausschnitt verlassen hat.
          const kA = achseAnteil();
          c.style.left = (Math.max(0, Math.min(100, anteil)) * kA).toFixed(2) + '%';
          c.style.opacity = (anteil < 0 || anteil > 100) ? '0.35' : '1';
        } else {
          c.style.left = (50 * achseAnteil()).toFixed(2) + '%';
          c.style.opacity = '1';
        }
      }
    }
  }

  const sp = $('spanne');
  if (sp) {
    const hz = bildSpanneHz(0);
    sp.textContent = hz ? (hz >= 1000 ? Math.round(hz / 1000) + ' kHz' : hz + ' Hz') : '';
  }

  // Waehrend des Wischens die ZIELfrequenz, nicht die gemeldete (2026-11-30).
  // Die Meldung kommt erst nach Drosselung und Rundweg zurueck -- ueber rv
  // spuerbar spaeter --, und dann laeuft die Zahl dem Finger hinterher.
  const kopfHz = (state.bildHalten && state.wischZielHz) ? state.wischZielHz
                                                         : s.vfo[state.trx][0];
  const [mhz, khz, hz] = hzText(kopfHz);
  $('hz').innerHTML = `${mhz}<span class="khz">${khz}</span><span class="dez">${hz}</span>`;
  $('band').textContent = bandFuer(kopfHz);

  // ── Das S-Meter darf nicht weiterzeigen, wenn niemand mehr misst ───────
  //
  // Hier stand nur `if (sm !== null)`, und `sm` behaelt nach einem Abriss
  // seinen letzten Wert. Am 2026-10-03 nachgemessen: Server weg bei 8 s, die
  // Kopfzeile sprang sofort auf "NICHT VERBUNDEN" und die Leuchte ging aus —
  // das S-Meter aber stand noch dreissig Sekunden spaeter auf "S7 · -82 dBm".
  //
  // Es ist das Instrument, das man beim Hoeren dauernd ansieht. Ein
  // eingefrorenes S7 sieht aus wie ein Signal, und genau diese Sorte
  // Zweideutigkeit hat an einem einzigen Tag dreimal Zeit gekostet
  // (schlafender AudioContext, bunter Wasserfall ohne Antenne,
  // Kopplungsblatt ueber intakter Verbindung).
  //
  // Dieselbe Regel wie beim Durchlassband: lieber nichts zeigen als etwas
  // Falsches.
  // Massstab ist `ready`, nicht der Socket: Messwerte kommen erst nach dem
  // Init-Burst. Ein offener Socket ohne Anmeldung liefert keine — und wuerde
  // den letzten Wert stehen lassen.
  const sm = s.smeter[state.trx];
  // Ohne abgestimmte Frequenz gibt es keinen Empfaenger — und damit auch
  // keinen Messwert.
  //
  // Steht TCI, haengt aber kein Funkgeraet dran, meldet Longpath als
  // Rueckfall -140 dBm (TciServer.cpp, rxSensorTimer: WDSP-Konvention fuer
  // "kein Kanal"). Die Seite machte daraus brav "S1 · -140 dBm" — eine
  // Messung, die niemand vorgenommen hat. Am 2026-10-03 live so gesehen,
  // waehrend der Panadapter daneben schon "kein Funkgeraet verbunden"
  // schrieb und die Frequenzanzeige ehrlich "—" zeigte. Drei Anzeigen,
  // zwei Wahrheiten.
  //
  // Geprueft wird die Frequenz, nicht der Zahlenwert des Pegels: -140 ist
  // Longpaths Konvention, ein fremder Server waehlt eine andere. Bei 0 Hz
  // ist dagegen jeder Server gemeint, und kein Funkgeraet steht je auf 0.
  const keinGeraet = !s.vfo[state.trx] || !s.vfo[state.trx][0];
  if (!link.ready || keinGeraet) {
    $('smeter').textContent = '—';
    $('sbar').style.width = '0%';
  } else if (sm !== null) {
    $('smeter').textContent = `${sEinheit(sm)} · ${Math.round(sm)} dBm`;
    // −127 dBm = S1, 6 dB je S-Stufe, S9 = −73, darueber bis +40 dB.
    // Gleiche Skala wie die Beschriftung darunter: S1 = -121 … S9+40 = -33.
    $('sbar').style.width = Math.max(0, Math.min(100, ((sm + 121) / 88) * 100)) + '%';
  }
}

function sEinheit(dbm) {
  // IARU R1 fuer Kurzwelle: S9 = -73 dBm, je S-Stufe 6 dB, also S1 = -121 dBm.
  // (Erst falsch gebaut mit -127 als S1 — das verschob die ganze Skala um
  // zwei Stufen nach oben, -92 dBm stand als S7 statt S6 da.)
  if (dbm >= -73) return 'S9+' + Math.round(dbm + 73);
  return 'S' + Math.max(1, Math.min(9, Math.floor((dbm + 121) / 6) + 1));
}

// ── Panadapter + Wasserfall ─────────────────────────────────────────────────
// ── Zeichenflaechen in der ECHTEN Aufloesung (2026-11-21) ──────────────────
//
// Bis hierher hatten #pan und #wf feste 373 x 96 / 373 x 160 Bildpunkte, und
// das Stilblatt streckte sie auf die Anzeigebreite. Kurve, Raster, dBm-Zahlen
// und Rufzeichen wurden in diese 373 Punkte gezeichnet und danach aufgezogen
// -- Schrift und Linien waren weich, am iPhone (Faktor 3) und am Desktop erst
// recht. Betreiber: „sehr unscharf".
//
// Jetzt:
//   * #pan hat die Groesse der Anzeige mal devicePixelRatio. Gezeichnet wird
//     in CSS-Punkten (panBreite x panHoehe); die Daten bleiben 373 Punkte und
//     werden dazwischen interpoliert.
//   * Der Wasserfall-PUFFER `wf` bleibt 373 x 160 (Daten und Zeilenvorschub
//     aendern sich nicht). Er wird nur noch nicht mehr gezeigt, sondern auf
//     das Anzeige-Canvas #wf (wfAnz) glatt hochskaliert.
//   * Das Raumbild rechnet in Anzeigeaufloesung (hoechstens Faktor 2), damit
//     die Rechenzeit im Rahmen bleibt.
// Den Datenstrom beruehrt nichts davon: es werden weiter DATENPUNKTE Punkte
// angefordert.
// WF_ZEILEN war 160. Betreiber 2026-11-22: „sollte langsamer sein". Der
// Puffer wird auf die Anzeigehoehe gestreckt, eine Zeile je Spektrum -- mit
// doppelt so vielen Zeilen laeuft das Bild halb so schnell und zeigt die
// doppelte Zeit. Datenstrom und Zeilenrate bleiben gleich.
const DATENPUNKTE = 373, WF_ZEILEN = 320;
// Notebook wie am Mac (2026-12-03, Betreiber: „die gestochen scharfe Grafik
// in Longpath mit den Farben ist ein großer Unterschied"): Mac-Longpath setzt
// die Flex auf so viele Punkte, wie das Fenster breit ist (xpixels); die App
// bat um 373 und streckte sie weich auf ~1500 Geraetepixel. Am Notebook jetzt
// 1024 -- die Grenze der Bruecke (flex_tci.py spectrum_start). Ein Byte je
// Punkt, 12 Bilder/s: rund 12 statt 4,5 kB/s. Handy und Tablet bleiben bei 373.
let punkte = DATENPUNKTE;
const punkteZiel = () => (document.body.classList.contains('nb') ? 1024 : DATENPUNKTE);
const pan = $('pan'), panCtx = pan.getContext('2d');
const wfAnz = $('wf'), wfAnzCtx = wfAnz.getContext('2d');
const wf = document.createElement('canvas');
wf.width = DATENPUNKTE; wf.height = WF_ZEILEN;
const wfCtx = wf.getContext('2d', { willReadFrequently: false });
const raumFl = document.createElement('canvas');
const raumCtx = raumFl.getContext('2d');
let wfLeer = true;          // noch keine Zeile da: die erste fuellt den ganzen Puffer
let wfDreck = true;        // der Puffer hat sich geaendert -> neu auf die Anzeige
let panAnteil = (() => { try { return Number(localStorage.getItem('handfunke.panAnteil')) || 0; } catch (e) { return 0; } })();
let balkenZieh = null;
// Teilung Panadapter/Wasserfall (Trennbalken, siehe unten), gemerkt im Browser.
function panAnteilAnwenden() {
  if (document.body.classList.contains('nb') && panAnteil >= 20 && panAnteil <= 85) {
    pan.style.setProperty('flex', '0 0 ' + panAnteil + '%', 'important');
  } else { pan.style.removeProperty('flex'); }
}
let panBreite = DATENPUNKTE, panHoehe = 96, wfAnzHoehe = 104, anzDpr = 1;
// Runde 54 (2026-12-04): die Frequenzachse endet am Notebook wie am Mac
// links vom 36-px-Streifen -- SpectrumWidget: specRect und wfRect sind
// w - effectiveStripW() breit, und effectiveStripW() ist immer kDbmStripW
// (auch angehalten; der breitere Zeitstreifen liegt dann UEBER dem Bild).
// Bis hierher lief die Achse der App ueber die volle Breite, und alles
// rechts stand 36 px weiter aussen als am Mac. Am Telefon gibt es keinen
// Streifen; dort bleibt es die volle Breite.
const STREIFEN_B = 36;
const achseBreite = () => (istNb() ? Math.max(1, panBreite - STREIFEN_B) : panBreite);
/** Anteil der Achse an der Breite des Feldes (fuer die %-Lagen im HTML). */
const achseAnteil = () => achseBreite() / Math.max(1, panBreite);

/** Groesse der Zeichenflaechen an die Anzeige anpassen -- nur bei Aenderung. */
function anzeigeAnpassen() {
  panAnteilAnwenden();   // zuerst teilen, dann messen
  const dpr = window.devicePixelRatio || 1;
  const rp = pan.getBoundingClientRect();
  const rw = wfAnz.getBoundingClientRect();
  if (!rp.width || !rw.width) { return; }
  const bw = Math.max(1, Math.round(rp.width));
  const ph = Math.max(1, Math.round(rp.height));
  const wh = Math.max(1, Math.round(rw.height));
  const pw = Math.round(bw * dpr), pH = Math.round(ph * dpr);
  if (pan.width !== pw || pan.height !== pH) { pan.width = pw; pan.height = pH; }
  const ww = Math.round(bw * dpr), wH = Math.round(wh * dpr);
  if (wfAnz.width !== ww || wfAnz.height !== wH) { wfAnz.width = ww; wfAnz.height = wH; }
  const rd = Math.min(dpr, 2);
  const rW = Math.round(bw * rd), rH = Math.round(wh * rd);
  if (raumFl.width !== rW || raumFl.height !== rH) { raumFl.width = rW; raumFl.height = rH; }
  panBreite = bw; panHoehe = ph; wfAnzHoehe = wh; anzDpr = dpr;
  // Runde 45: wo im Feld das Spektrum endet (ueber Skala 32 und Bandplan
  // 10 = BP_HOEHE, hier noch nicht definiert) und der Wasserfall beginnt --
  // der Durchlass ist dort anders gefaerbt (stil.css, drawVfoMarker).
  if (istNb()) {
    const rs = $('scope').getBoundingClientRect(), st = $('scope').style;
    st.setProperty('--spek-u', Math.round(rp.top - rs.top + ph - 32 - 10) + 'px');
    st.setProperty('--wf-o', Math.round(rw.top - rs.top) + 'px');
  }
  punkteSetzen();
  wfZeigen();
}

/** Punktzahl an die Ansicht anpassen: Puffer neu, Server neu bitten.
 *  Die alte Historie passt nicht in die neue Breite -- sie wird verworfen. */
function punkteSetzen() {
  const ziel = punkteZiel();
  if (ziel === punkte) { return; }
  punkte = ziel;
  wf.width = punkte; wf.height = WF_ZEILEN;
  wfPuff.width = punkte; wfPuff.height = WF_ZEILEN;
  zeile = wfCtx.createImageData(punkte, 1);
  wfRing = null; wfRingCtx = null; ringKopf = 0; ringAnzahl = 0; wfLive = true; wfVersatz = 0;
  wfLeer = true; wfDreck = true;
  if (link.st && link.st.spektrumBestaetigt) {
    link.send(`spectrum_start:${state.trx},${punkte},12,${state.spanneHz}`);
  }
}

/** Den Wasserfall-Puffer glatt auf die Anzeige bringen. */
/** Achsenbreite des Wasserfalls in Geraetepixeln der Anzeige. */
const wfAchseGeraet = () => Math.round(wfAnz.width * achseAnteil());
function wfZeigen() {
  if (raumZeigen && raumbild) {
    wfAnzCtx.drawImage(raumFl, 0, 0, raumFl.width, raumFl.height, 0, 0, wfAnz.width, wfAnz.height);
    return;
  }
  wfAnzCtx.imageSmoothingEnabled = true;
  wfAnzCtx.imageSmoothingQuality = 'high';
  // Runde 54: das Bild endet wie wfRect links vom Streifen; dahinter der
  // Grund kAppBg (#08080a, die Loeschfarbe des GPU-Wegs am Mac).
  const zb = wfAchseGeraet();
  if (zb < wfAnz.width) { wfAnzCtx.fillStyle = '#08080a'; wfAnzCtx.fillRect(zb, 0, wfAnz.width - zb, wfAnz.height); }
  if (!wfLive && wfRing && istNb()) { ringZeigen(); }
  else { wfAnzCtx.drawImage(wf, 0, 0, wf.width, wf.height, 0, 0, zb, wfAnz.height); }
  if (istNb()) { zeitStreifen(); }
}

// ── Zeitstreifen am Wasserfall wie am Mac (2026-12-03) ─────────────────────
// SpectrumWidget::drawTimeScale: rechts ein Streifen von kDbmStripW = 36 px,
// halbdurchsichtig in kPanelBg (Alpha 220), keine Trennlinie; alle 5 s ein
// 4 px langer Strich in kTextTertiary und „Ns" in kSpectrumGridText, Schrift
// kFontMicro (7 px). Die Zeit je Zeile misst die App selbst, weil die
// Bildrate vom Geraet abhaengt (Flex ~12/s, Longpath-TCI anders). LIVE und
// Zuruecklaufen siehe unten (wfRing).
const wfZeilenZeiten = [];
function wfZeileGezaehlt() {
  const t = performance.now();
  wfZeilenZeiten.push(t);
  while (wfZeilenZeiten.length > 2 && t - wfZeilenZeiten[0] > 3000) { wfZeilenZeiten.shift(); }
}
function msJeWfZeile() {
  const n = wfZeilenZeiten.length;
  return n < 3 ? 0 : (wfZeilenZeiten[n - 1] - wfZeilenZeiten[0]) / (n - 1);
}
function zeitStreifen() {
  const msJeZeile = msJeWfZeile();
  if (!(msJeZeile > 0)) { return; }
  const dpr = anzDpr, h = wfAnzHoehe;
  const gesamtS = WF_ZEILEN * msJeZeile / 1000;          // so viel Zeit zeigt das Bild
  if (!(gesamtS > 0)) { return; }
  const c = wfAnzCtx;
  c.save();
  c.scale(dpr, dpr);
  const sb = zeitStreifenBreite();
  const x0 = panBreite - sb;
  c.fillStyle = 'rgba(12,12,14,' + (220 / 255).toFixed(3) + ')';
  c.fillRect(x0, 0, sb, h);
  c.font = '7px -apple-system, system-ui, sans-serif';
  c.textBaseline = 'middle';
  const oben = 4, hoehe = h - oben;
  for (let sek = 0; sek <= gesamtS; sek += 5) {
    const y = oben + Math.round(sek / gesamtS * hoehe);
    if (y > h - 5) { continue; }
    c.fillStyle = '#909096'; c.fillRect(x0, y, 4, 1);
    c.fillStyle = '#9aa0a8';
    if (wfLive) {
      c.fillText(sek + 's', x0 + 6, y);
    } else {
      // Angehalten: die UTC-Zeit der Zeile, rechtsbuendig, wie
      // pausedTimeLabelForAge ("-HH:mm:ssZ").
      const t = ringZeitFuerAlter(wfVersatz + Math.round(sek * 1000 / msJeZeile));
      if (t) {
        const d = new Date(t), zz = (v) => String(v).padStart(2, '0');
        const txt = '-' + zz(d.getUTCHours()) + ':' + zz(d.getUTCMinutes()) + ':' + zz(d.getUTCSeconds()) + 'Z';
        c.textAlign = 'right'; c.fillText(txt, panBreite - 4, y); c.textAlign = 'left';
      }
    }
  }
  c.restore();
}

// ── LIVE und Zuruecklaufen im Wasserfall wie am Mac (2026-12-03) ────────────
//
// SpectrumWidget (Sub-Epic E, aus AetherSDR): der Wasserfall merkt sich eine
// lange Historie. Zieht man den Zeitstreifen rechts nach OBEN, laeuft das
// Bild zurueck (die ganze Streifenhoehe = die ganze Historie); dann ist es
// angehalten, der Streifen wird 72 px breit und zeigt UTC-Zeiten, und der
// LIVE-Knopf leuchtet rot. Ein Klick auf LIVE kehrt zurueck. Angehalten
// waechst der Versatz mit jeder neuen Zeile, damit das Bild wirklich steht.
//
// Abweichungen: der Mac haelt 20 min; hier 6000 Zeilen (an der Flex mit
// ~12 Zeilen/s gut 8 min, 9 MB), und nur am Notebook, wo der Streifen
// steht. Der LIVE-Knopf ist angehalten 40 x 16 statt 40 x 20, weil die
// Frequenzskala der App 18 px hoch ist (am Mac 28).
const WF_RING = 6000;
let wfRing = null, wfRingCtx = null, ringKopf = 0, ringAnzahl = 0;
const ringZeiten = new Float64Array(WF_RING);
let wfLive = true, wfVersatz = 0;
const zeitStreifenBreite = () => (wfLive ? 36 : 72);

function ringBereit() {
  if (wfRing || !istNb()) { return !!wfRing; }
  wfRing = document.createElement('canvas');
  wfRing.width = punkte; wfRing.height = WF_RING;
  wfRingCtx = wfRing.getContext('2d');
  wfRingCtx.fillStyle = WF_BG; wfRingCtx.fillRect(0, 0, wfRing.width, WF_RING);
  return true;
}
/** Neueste Zeile oben: der Kopf laeuft rueckwaerts durch den Ring. */
function ringZeile(bild) {
  if (!ringBereit()) { return; }
  ringKopf = (ringKopf - 1 + WF_RING) % WF_RING;
  wfRingCtx.putImageData(bild, 0, ringKopf);
  ringZeiten[ringKopf] = Date.now();
  if (ringAnzahl < WF_RING) { ringAnzahl++; }
  if (!wfLive) { wfVersatz = Math.min(wfVersatz + 1, maxVersatz()); }
}
const maxVersatz = () => Math.max(0, ringAnzahl - WF_ZEILEN);
function ringZeitFuerAlter(alter) {
  if (alter < 0 || alter >= ringAnzahl) { return 0; }
  return ringZeiten[(ringKopf + alter) % WF_RING];
}
function ringLeeren() {
  if (wfRing) { wfRingCtx.fillStyle = WF_BG; wfRingCtx.fillRect(0, 0, wfRing.width, WF_RING); }
  ringAnzahl = 0; ringKopf = 0; ringZeiten.fill(0);
  wfLive = true; wfVersatz = 0;
}
/** WF_ZEILEN Zeilen ab dem Versatz auf die Anzeige -- hoechstens zwei
 *  Stuecke, weil der Ring am Ende umbricht. */
function ringZeigen() {
  const k = wfAnz.height / WF_ZEILEN;
  const zb = wfAchseGeraet();
  wfAnzCtx.fillStyle = WF_BG; wfAnzCtx.fillRect(0, 0, zb, wfAnz.height);
  let start = (ringKopf + wfVersatz) % WF_RING, rest = WF_ZEILEN, dy = 0;
  while (rest > 0) {
    const n = Math.min(rest, WF_RING - start);
    wfAnzCtx.drawImage(wfRing, 0, start, wfRing.width, n, 0, dy * k, zb, n * k);
    rest -= n; dy += n; start = 0;
  }
}
function wfLiveSetzen(live) {
  if (live) { wfVersatz = 0; }
  if (wfLive === live) { return; }
  wfLive = live; wfDreck = true;
}
/** LIVE-Knopf rechts in der Frequenzskala, wie waterfallLiveButtonRect. */
function liveKnopfRechteck(W, y0) {
  // SpectrumWidget::waterfallLiveButtonRect: 32x16 (+2) live, 40x20 (+4)
  // angehalten, oben in der Skala; y0 ist die Unterkante der Kurve, darunter
  // liegt erst der Trennbalken (kDividerH 4).
  const w = wfLive ? 32 : 40, h = wfLive ? 16 : 20;
  return { x: W - w - 2, y: y0 + 4 + (wfLive ? 2 : 4), w, h };
}
function liveKnopfZeichnen(W, y0) {
  const r = liveKnopfRechteck(W, y0), c = panCtx;
  c.beginPath(); c.roundRect(r.x + .5, r.y + .5, r.w - 1, r.h - 1, 6);
  if (wfLive) {
    const g = c.createLinearGradient(0, r.y, 0, r.y + r.h);
    // Runde 111: Style::paintRaisedChip wie am Mac -- kGlassBtnTop #222227
    // -> kGlassBtnBot #141417, Rand kBorder #2c2c31, Lichtkante oben
    // (Weiss 18/255), Schattenkante unten (Schwarz 110/255).
    g.addColorStop(0, '#222227'); g.addColorStop(1, '#141417');
    c.fillStyle = g; c.fill(); c.strokeStyle = '#2c2c31'; c.stroke();
    c.fillStyle = 'rgba(255,255,255,' + (18 / 255).toFixed(3) + ')'; c.fillRect(r.x + 1, r.y + 1, r.w - 2, 1);
    c.fillStyle = 'rgba(0,0,0,' + (110 / 255).toFixed(3) + ')'; c.fillRect(r.x + 1, r.y + r.h - 2, r.w - 2, 1);
  } else {
    // Angehalten: kTxRed #c25a5c mit kRedBorder #a86b6d (SpectrumWidget).
    c.fillStyle = '#c25a5c'; c.fill(); c.strokeStyle = '#a86b6d'; c.stroke();
  }
  c.font = 'bold 7px -apple-system, system-ui, sans-serif';
  c.textAlign = 'center'; c.textBaseline = 'middle';
  c.fillStyle = wfLive ? '#a6a6ac' : '#fff';
  c.fillText('LIVE', r.x + r.w / 2, r.y + r.h / 2 + .5);
  c.textAlign = 'left'; c.textBaseline = 'alphabetic';
}
// Bedienung: vor den Abstimm-Handlern des Rahmens (#scope), darum hier am
// Canvas selbst und mit stopPropagation -- ein Griff an den Zeitstreifen
// darf nie das Geraet verstimmen.
let wfZieh = null;
const imStreifen = (e) => wfRing && istNb() && e.offsetX >= panBreite - zeitStreifenBreite();
wfAnz.addEventListener('pointerdown', (e) => {
  if (!imStreifen(e)) { return; }
  e.stopPropagation(); e.preventDefault();
  wfZieh = { y: e.clientY, v: wfVersatz };
  wfAnz.setPointerCapture(e.pointerId);
});
wfAnz.addEventListener('pointermove', (e) => {
  if (!wfZieh) { wfAnz.style.cursor = imStreifen(e) ? 'ns-resize' : imDurchlass(e) ? 'ew-resize' : istNb() ? 'crosshair' : ''; return; }
  e.stopPropagation();
  const max = maxVersatz();
  const dy = wfZieh.y - e.clientY;                 // nach oben = zurueck
  const neu = Math.max(0, Math.min(max, wfZieh.v + Math.round(dy / Math.max(1, wfAnzHoehe) * max)));
  if (neu !== wfVersatz) {
    wfVersatz = neu;
    if (neu > 0) { wfLive = false; }
    wfDreck = true;
  }
});
['pointerup', 'pointercancel'].forEach((ev) => wfAnz.addEventListener(ev, (e) => {
  if (!wfZieh) { return; }
  e.stopPropagation(); wfZieh = null;
}));
// Lage im Panadapter aus clientX/Y: offsetX/Y stimmt bei skalierter
// Darstellung nicht (gemessen 2026-12-03: 60 statt 329 px).
const panPunkt = (e) => { const b = pan.getBoundingClientRect(); return [e.clientX - b.left, e.clientY - b.top]; };
const imLiveKnopf = (e) => {
  if (!wfRing || !istNb()) { return false; }
  const r = liveKnopfRechteck(panBreite, panHoehe - 32);
  const [x, y] = panPunkt(e);
  return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
};
// ── Trennbalken ziehen wie am Mac (2026-12-03) ─────────────────────────────
// SpectrumWidget: der 4-px-Balken (kDividerH) zwischen Kurve und Skala setzt
// m_spectrumFrac. Hier: Anteil des Panadapters an der Flaeche, 20..85 %,
// gemerkt im Browser. Greifzone 4 px Balken plus je 3 px.
const imBalken = (e) => {
  if (!istNb()) { return false; }
  const y0 = panHoehe - 32;
  const y = panPunkt(e)[1];
  return y >= y0 - 3 && y <= y0 + 4 + 3;
};
// Runde 58: am dBm-Streifen ziehen schiebt den Bereich wie m_draggingDbm
// (refLevel = Start + dy * Bereich / specH, -160..+20). Die Pfeilreihe
// oben (▲▼) ist HTML und faengt ihre Klicks selbst.
const imDbmStreifen = (e) => {
  if (!istNb()) { return false; }
  const [x, y] = panPunkt(e);
  return x >= achseBreite() && y >= 18 && y < panHoehe - 32;
};
let dbmZieh = null;
// Runde 59: ueber dem Durchlass (samt kFilterGrab 5 px daneben) der
// Zeiger ↔ wie SpectrumWidget::mouseMoveEvent -- dort zieht man den VFO.
// Die Kanten selbst ziehen in der App nicht (30.11.); ein Zug dort stimmt
// ab wie im Durchlass, also derselbe Zeiger.
const imDurchlass = (e) => {
  const d = $('durchlass');
  if (!istNb() || !d || d.style.display !== 'block') { return false; }
  const b = d.getBoundingClientRect();
  return e.clientX >= b.left - 5 && e.clientX <= b.right + 5;
};
pan.addEventListener('pointerdown', (e) => {
  if (imDbmStreifen(e) && e.button === 0) {
    e.stopPropagation(); e.preventDefault();
    try { pan.setPointerCapture(e.pointerId); } catch (x) {}
    dbmZieh = { y: e.clientY, v: nbVersatzDb };
    return;
  }
  if (imLiveKnopf(e)) {
    e.stopPropagation(); e.preventDefault();
    wfLiveSetzen(true);
    return;
  }
  if (imBalken(e)) {
    e.stopPropagation(); e.preventDefault();
    try { pan.setPointerCapture(e.pointerId); } catch (x) {}
    balkenZieh = { id: e.pointerId };
  }
});
pan.addEventListener('pointermove', (e) => {
  if (dbmZieh) {
    e.stopPropagation();
    const rp = pan.getBoundingClientRect();
    const hSpek = (panHoehe - 32) * (rp.height / panHoehe);
    const bereich = nbDeckeDb || NB_SPANNE_DB;
    const ziel = dbmZieh.v + (e.clientY - dbmZieh.y) * bereich / Math.max(1, hSpek);
    nbVersatz(ziel - nbVersatzDb, false);
    return;
  }
  if (balkenZieh) {
    e.stopPropagation();
    const r = $('scope').getBoundingClientRect();
    // Unterkante des Panadapters = Balken + Skala darunter (32 px)
    const anteil = (e.clientY - r.top + 32) / r.height * 100;
    const neu = Math.round(Math.max(20, Math.min(85, anteil)));
    if (neu !== panAnteil) {
      panAnteil = neu;
      panAnteilAnwenden();
      anzeigeAnpassen();   // der Beobachter sieht nur .scope, nicht die Teilung
    }
    return;
  }
  // Notebook: sonst Fadenkreuz wie SpectrumWidget (Qt::CrossCursor).
  pan.style.cursor = imLiveKnopf(e) ? 'pointer' : imBalken(e) ? 'row-resize'
    : imDbmStreifen(e) ? 'ns-resize'
    : (imDurchlass(e) && panPunkt(e)[1] < panHoehe - 32) ? 'ew-resize' : istNb() ? 'crosshair' : '';
});
['pointerup', 'pointercancel'].forEach((ev) => pan.addEventListener(ev, (e) => {
  if (dbmZieh) {
    e.stopPropagation(); dbmZieh = null;
    try { localStorage.setItem('handfunke.nbVersatz', String(nbVersatzDb)); } catch (x) {}
    return;
  }
  if (!balkenZieh) { return; }
  e.stopPropagation(); balkenZieh = null;
  try { localStorage.setItem('handfunke.panAnteil', String(panAnteil)); } catch (x) {}
}));
const N = 1024;
const fft = new Fft(N);
const spec = new Float32Array(N);
const glatt = new Float32Array(N);        // eigene FFT (Rückfall)
let specServer = new Float32Array(0);     // fertig vom Server (Regelfall), Kurve
let hatSpektrum = false;
/** Kein Funkgeraet: kein I/Q seit 2 s -- dieselbe Bedingung wie „kein
 *  Funkgerät verbunden" im Panadapter. Die Zeiger ruhen dann am Anschlag
 *  (NeedleInstrument::setOffline, InstrumentApplet: nicht Connected). */
const funkAus = () => !hatSpektrum || (performance.now() - letzteIq > 2000);
// ── Mittelung wie Longpath am Mac (2026-12-04) ─────────────────────────────
// Betreiber, zwei Bilder nebeneinander: „schön wäre es, wenn man keinen
// unterschied zwischen longpath und app kennt". Am Mac lag das Rauschen bei
// S4, in der App bei S8, die Kurve zappelte und der Wasserfall blieb blau.
// Grund: Longpath mittelt, die App kaum (0,6/0,4 in dB, ~0,15 s). Martins
// Einstellungen: DisplaySpectrumAveraging=1 (Recursive, in Leistung),
// DisplaySpectrumAverageTimeMs=2500, DisplaySpectrumTraceSmoothing=1
// (Light: Dreieck in Leistung, 50 Hz je Seite, mindestens 1 Punkt);
// DisplayWaterfallAveraging=3 (LogRecursive, in dB), 1000 ms.
// Faktor je Rahmen exp(-dt/tau) aus der gemessenen Zeit wie
// SpectrumWidget.cpp (nicht aus einer angenommenen Bildrate).
const KURVE_TAU_S = 2.5, WF_TAU_S = 1.0, GLAETTUNG_HZ = 50;
// Runde 83: Trace smoothing / Trace speed im ⚙ wie am Mac.
// glaetteFuerBild: kHz {0,50,100,200,400}, kPunkte {0,1,2,4,8};
// spurZeitSek: Zeit / kSchneller {1,1,2,4,8}.
const GLATT_HZ = [0, 50, 100, 200, 400], GLATT_PUNKTE = [0, 1, 2, 4, 8], GLATT_SCHNELLER = [1, 1, 2, 4, 8];
const glattStufe = () => Math.max(0, Math.min(4, (typeof anzeigeOpt === 'object' && Number.isInteger(anzeigeOpt.glatt)) ? anzeigeOpt.glatt : 1));
const kurveTauS = () => {
  const ms = (typeof anzeigeOpt === 'object' && anzeigeOpt.spurMs > 0) ? anzeigeOpt.spurMs : KURVE_TAU_S * 1000;
  return Math.max(10, ms) / 1000 / GLATT_SCHNELLER[glattStufe()];
};
let specLeistung = new Float64Array(0);   // Kurve: gemittelte Leistung (mW)
let specWf = new Float32Array(0);         // Wasserfall: gemittelt in dB
let specZeit = 0;
var mittelNeu = true;   // var: wasserfallLeeren() kann vor dieser Zeile laufen
function mitteln(v) {
  const n = v.length, jetzt = performance.now();
  if (mittelNeu || specLeistung.length !== n) {
    specLeistung = new Float64Array(n); specWf = new Float32Array(n);
    specServer = new Float32Array(n);
    for (let i = 0; i < n; i++) { specLeistung[i] = Math.pow(10, v[i] / 10); specWf[i] = v[i]; }
    mittelNeu = false;
  } else {
    const dt = Math.min(1, Math.max(0.001, (jetzt - specZeit) / 1000));
    const ak = Math.exp(-dt / kurveTauS()), aw = Math.exp(-dt / WF_TAU_S);
    for (let i = 0; i < n; i++) {
      specLeistung[i] = ak * specLeistung[i] + (1 - ak) * Math.pow(10, v[i] / 10);
      specWf[i] = aw * specWf[i] + (1 - aw) * v[i];
    }
  }
  specZeit = jetzt;
  // Light-Glaettung nur fuers Bild (SpectrumWidget::glaetteFuerBild).
  const spanne = bildSpanneHz(0), gs = glattStufe();
  if (gs === 0) {
    for (let i = 0; i < n; i++) { specServer[i] = specLeistung[i] > 0 ? 10 * Math.log10(specLeistung[i]) : v[i]; }
    return;
  }
  const halb = Math.min(Math.floor(n / 2), Math.max(GLATT_PUNKTE[gs],
    spanne > 0 ? Math.round(GLATT_HZ[gs] * (n - 1) / spanne) : 1));
  for (let i = 0; i < n; i++) {
    let summe = 0, gew = 0;
    const von = Math.max(0, i - halb), bis = Math.min(n - 1, i + halb);
    for (let j = von; j <= bis; j++) { const g = halb + 1 - Math.abs(j - i); summe += g * specLeistung[j]; gew += g; }
    specServer[i] = summe > 0 ? 10 * Math.log10(summe / gew) : v[i];
  }
}

// ── Die Wasserfallrampe „Gedaempft" ────────────────────────────────────────
//
// Seit 2026-10-08 Wert fuer Wert dieselbe wie in SpectrumWidget.cpp
// (mutedStops): dieselben sieben Stuetzpunkte an denselben Stellen, aus
// denselben Rollen. Betreiber: "die grafik vom longpath software 1:1 auf
// das app in bezug auf farben und hintergrund".
//
// Die blaue Fassung bleibt als EINE Zeile erhalten (WASSERFALL_BLAU) --
// sie wurde fuer das Telefon im Hellen gebaut, und das laesst sich nur
// draussen entscheiden, nicht hier. Was dabei zu bedenken ist:
//
// Warum: am Schreibtisch fuellt der Wasserfall ein halbes Fenster, da traegt
// Grau. Am Telefon ist er eine Handflaeche gross und wird oft im Hellen
// angesehen — dort verschwand alles unterhalb eines starken Traegers in
// einem einzigen gleichfoermigen Grau, obwohl er ein Drittel der Hoehe
// bekommt. Betreiber hat am 2026-10-01 die Richtung „Glas und Tiefe"
// gewaehlt, in der dieser Boden blau ist.
//
// Was NICHT uebernommen wird, obwohl es naheliegt: Longpaths
// WfColorScheme::ClarityBlue. Die ist lesbar, laeuft oben aber ueber Gruen
// und Gelb nach Rot — genau der Regenbogen, den „Gedaempft" 2026-08-15
// bewusst abgeschafft hat, und Rot ist hier der Warnung vorbehalten.
// Geaendert ist also nur die Grundfarbe, nicht der Aufbau: Boden
// verschwindet, Waerme erst oben, Weiss ganz oben.
//
// Die Lage der Stuetzpunkte ist am laufenden Bild nachgezogen: mit dem
// Original lagen die Traeger der Attrappe im graublauen Teil und blieben
// kuehl, obwohl sie das Lauteste im Bild waren. Der warme Ton beginnt
// jetzt bei 0,60 statt 0,78, der Boden bleibt unveraendert dunkel.
//
// Zweiter Durchgang 2026-10-02: die ersten 30 % der Rampe waren praktisch
// schwarz, also eine Totzone von fast einem Drittel. Zusammen mit dem zu hoch
// liegenden Boden (siehe dort) blieb eine leise Station unsichtbar. Der dunkle
// Teil ist jetzt auf 18 % gestaucht und der Boden eine Spur heller, damit man
// SIEHT, dass dort Rauschen ist und nicht etwa nichts ankommt. Der Aufbau
// bleibt: Blau unten, Waerme oben, Weiss ganz oben, kein Rot.
// EINE Zeile, zwei Fassungen. true = die blaue von vor dem 2026-10-08.
const WASSERFALL_BLAU = false;
document.documentElement.dataset.wasserfall = WASSERFALL_BLAU ? 'blau' : 'longpath';

// Longpath, SpectrumWidget.cpp mutedStops: app-bg / panel / border /
// text-inactive / instrument-glow-hi / measured / instrument-face, an den
// Stellen 0 / .30 / .48 / .64 / .78 / .92 / 1.
// Mac-Look (2026-11-21, Foto von Mac-Longpath): Wasserfall blau -> cyan ->
// gruen -> gelb; kein Rot, kein Orange im Bild.
const STOPS_LONGPATH = [[0,[0,6,70]],[.22,[0,24,140]],[.42,[0,90,225]],[.58,[0,195,240]],
                        [.74,[30,222,100]],[.90,[222,232,40]],[1,[255,255,232]]];
const STOPS_BLAU     = STOPS_LONGPATH;
const STOPS = WASSERFALL_BLAU ? STOPS_BLAU : STOPS_LONGPATH;
// Notebook wie Longpath am Mac (2026-11-30, Betreiber: die App am MacBook
// „sieht grafisch anders aus"). Martins Longpath steht auf
// DisplayWfColorScheme=0 = WfColorScheme::Default, die Stufen aus
// SpectrumWidget.cpp kDefaultStops (nach AetherSDR): schwarz, dunkelblau,
// blau, cyan, gruen, gelb, rot. Handy und Tablet behalten ihre Rampe.
const STOPS_NB = [[0,[0,0,0]],[.15,[0,0,128]],[.30,[0,64,255]],[.45,[0,200,255]],
                  [.60,[0,220,0]],[.80,[255,255,0]],[1,[255,0,0]]];
let rampeStops = STOPS;

// ── Anzeige-Optionen am Notebook (⚙ im Panadapter-Kopf, 2026-12-03) ─────────
// Wie das Display-Flyout am Mac (SpectrumOverlayPanel::buildDisplayFlyout):
// Scheme, WF Gain, Black Lvl, Fill Alpha, Grid Lines; dazu WF Rate.
// Paletten 1:1 aus SpectrumWidget.cpp (kEnhancedStops usw., hex -> dezimal).
const SCHEMEN = {
  Default: STOPS_NB,
  Enhanced: [[0,[0,0,0]],[.107,[5,6,76]],[.199,[8,18,164]],[.236,[13,56,220]],
    [.306,[16,110,239]],[.398,[20,162,237]],[.487,[24,198,210]],[.565,[34,214,162]],
    [.635,[60,222,106]],[.684,[116,227,62]],[.731,[178,230,38]],[.783,[226,220,26]],
    [.846,[247,182,20]],[.905,[252,138,24]],[.960,[255,92,34]],[1,[255,42,42]]],
  Spectran: [[0,[0,0,0]],[.10,[32,0,64]],[.25,[0,0,255]],[.40,[0,192,0]],
    [.55,[255,255,0]],[.70,[255,128,0]],[.85,[255,0,0]],[1,[255,255,255]]],
  BlackWhite: [[0,[0,0,0]],[1,[255,255,255]]],
  LinLog: [[0,[0,0,0]],[.10,[0,0,96]],[.25,[0,64,192]],[.50,[0,192,192]],
    [.65,[0,224,64]],[.80,[255,192,0]],[1,[255,0,0]]],
  LinRad: [[0,[0,0,0]],[.15,[16,16,120]],[.30,[32,80,200]],[.50,[0,200,255]],
    [.70,[200,255,120]],[.85,[255,200,0]],[1,[255,32,0]]],
  'Clarity Blue': [[0,[0,0,0]],[.180,[2,7,28]],[.226,[5,21,64]],[.264,[8,40,108]],
    [.298,[12,63,153]],[.325,[17,89,190]],[.355,[20,118,214]],[.397,[22,147,223]],
    [.453,[24,172,212]],[.523,[29,190,178]],[.588,[44,202,138]],[.644,[80,210,96]],
    [.694,[138,218,60]],[.746,[196,221,36]],[.795,[238,212,24]],[.855,[248,172,20]],
    [.911,[251,130,24]],[.962,[253,88,34]],[1,[255,42,42]]],
  // Longpaths neuere Schemata (SpectrumWidget.cpp: mutedStops, kSlateBlueStops,
  // kNightStops, kFt8AmberStops, kTealStops), Stufen 1:1 uebernommen.
  Muted: [[0,[8,8,10]],[0.3,[12,12,14]],[0.48,[44,44,49]],[0.64,[88,88,94]],[0.78,[129,123,92]],[0.92,[216,165,95]],[1,[242,242,236]]],
  'Slate blue': [[0,[5,5,7]],[0.28,[5,5,7]],[0.45,[22,28,38]],[0.62,[52,70,90]],[0.8,[106,132,160]],[0.93,[168,188,210]],[1,[221,228,236]]],
  Night: [[0,[3,3,3]],[0.3,[3,3,3]],[0.5,[28,18,10]],[0.7,[60,38,20]],[0.88,[98,66,31]],[1,[122,85,48]]],
  'FT8 amber': [[0,[5,5,7]],[0.25,[5,5,7]],[0.4,[82,41,14]],[0.55,[163,82,28]],[0.72,[255,138,44]],[0.85,[255,170,58]],[1,[255,170,70]]],
  'Teal green': [[0,[5,5,7]],[0.28,[5,5,7]],[0.45,[14,44,40]],[0.62,[33,112,95]],[0.8,[79,184,155]],[0.93,[159,224,200]],[1,[224,244,236]]],
};
// Grundwerte = Longpaths eigene (DisplayWfColorGain 45, DisplayWfBlackLevel
// 104, DisplayPanFill False -> Fill 0, Gitter an). Bei diesen Werten sieht
// der Wasserfall genau aus wie vorher.
// Runde 82: Anzeigezeile (zFreq/zS/zSwr wie panReadouts, Martins Stand
// frequency an, smeter aus, swr an) und sSkala (DisplaySUnitsScale True).
const ANZEIGE_GRUND = { schema: 'Default', gain: 100, black: 125, fill: 0, grid: true, rate: 1,
  zFreq: true, zS: false, zSwr: true, sSkala: true, glatt: 1, spurMs: 2500, pSchema: 'Standard', spotsAus: [] };
const anzeigeOpt = (() => {
  try { return Object.assign({}, ANZEIGE_GRUND, JSON.parse(localStorage.getItem('handfunke.anzeige') || '{}')); }
  catch (e) { return Object.assign({}, ANZEIGE_GRUND); }
})();
if (!SCHEMEN[anzeigeOpt.schema]) { anzeigeOpt.schema = 'Default'; }
// Farbschema::durchlassFuer (Farbschema.cpp): Flaeche, Alpha oben/unten,
// Kante mit Alpha 190. Standard = Filterfarbe aus dem Setup (Stilblatt).
const DURCHLASS_SCHEMEN = {
  'FT8 amber': ['#e8862e', 0.48, 0.14, '#f0a050'],
  'Brass (muted)': ['#a88a5c', 0.20, 0.03, '#c2924f'],
  'Teal green': ['#2fa58a', 0.36, 0.10, '#5fc8ac'],
  'Slate blue': ['#6a88a8', 0.32, 0.08, '#8aa4c0'],
  'Night': ['#8a6a3a', 0.20, 0.04, '#7a5e36'],
};
const hexA = (h, a) => 'rgba(' + parseInt(h.slice(1, 3), 16) + ',' + parseInt(h.slice(3, 5), 16) + ',' + parseInt(h.slice(5, 7), 16) + ',' + a.toFixed(3) + ')';
function zeileAnwenden() {
  const sch = DURCHLASS_SCHEMEN[anzeigeOpt.pSchema], st = document.body.style;
  if (sch) {
    st.setProperty('--pd-o', hexA(sch[0], sch[1])); st.setProperty('--pd-u', hexA(sch[0], sch[2]));
    st.setProperty('--pd-k', hexA(sch[3], 190 / 255));
  } else { ['--pd-o', '--pd-u', '--pd-k'].forEach((k) => st.removeProperty(k)); }
  const b = document.body.classList;
  b.toggle('ohneFreqZeile', !anzeigeOpt.zFreq);
  b.toggle('ohneSZeile', !anzeigeOpt.zS);
  b.toggle('ohneSwrZeile', !anzeigeOpt.zSwr);
}
function anzeigeSetzen(k, v) {
  if (!(k in ANZEIGE_GRUND)) { return; }
  anzeigeOpt[k] = v;
  if (!SCHEMEN[anzeigeOpt.schema]) { anzeigeOpt.schema = 'Default'; }
  try { localStorage.setItem('handfunke.anzeige', JSON.stringify(anzeigeOpt)); } catch (e) {}
  zeileAnwenden();
}
zeileAnwenden();
const istNb = () => document.body.classList.contains('nb');

// Flaechen aus EINER Quelle: die Panadapter-Flaeche steht im Stilblatt
// (--pan-bg, von data-wasserfall geschaltet), der leere Wasserfall ist der
// Boden der Rampe selbst. Zwei Zahlen fuer dieselbe Flaeche laufen sonst
// beim naechsten Feinschliff auseinander.
const PAN_BG = getComputedStyle(document.documentElement)
                 .getPropertyValue('--pan-bg').trim() || '#08080a';
const WF_BG  = 'rgb(' + STOPS[0][1].join(',') + ')';
// Spanne des Wasserfalls wie Longpaths Wasserfall-AGC (SpectrumWidget.cpp,
// m_wfAgcRunMin/Max): unten unter dem Rauschboden, oben am geglaetteten
// Staerksten -- der lauteste Traeger erreicht das Rot der Rampe, das Rauschen
// liegt im Blau. Vorher: Boden + 42 dB fest, dort kam fast nichts ins Rot.
// Mindestens 30 dB, damit ein leeres Band nicht bunt wird.
// Notebook: wie Longpath mit Clarity (ClarityController: Boden -5 / +55 dB,
// Boden = 30. Perzentil der Wasserfallpunkte, je Zeile mit 0,05 geglaettet,
// SpectrumWidget.cpp ~7600) und danach die Schnitte der Schieber
// (waterfallIntensityF: low + (125-Black)*0,4, high - Gain*0,3). Mit
// Martins 125/100 ist das Boden -5 bis +25 dB: Rauschen dunkelblau, Signale
// gruen bis rot -- vorher lag fast alles im Blau.
let wfPixBoden = null;
function wfPixBodenNachfuehren(zeileDb) {
  const s = Float32Array.from(zeileDb).sort();
  const p30 = s[Math.floor(s.length * 0.30)];
  if (!Number.isFinite(p30)) { return; }
  wfPixBoden = (wfPixBoden === null) ? p30 : 0.05 * p30 + 0.95 * wfPixBoden;
}
function wfSpanne() {
  if (istNb() && state.hatSpektrumstrom && wfPixBoden !== null) {
    const lo = wfPixBoden - 5 + (125 - anzeigeOpt.black) * 0.4;
    let hi = wfPixBoden + 55 - anzeigeOpt.gain * 0.3;
    if (hi - lo < 6) { hi = lo + 6; }
    return [lo, hi];
  }
  let lo = state.wfBoden - 10;
  const ueber = state.hfAbstand === null ? 32 : state.hfAbstand - 2;
  let hi = state.wfBoden + Math.max(20, ueber);
  if (istNb()) {
    // Mac: Black Lvl hebt die Untergrenze um (125-b)*0,4 dB, WF Gain senkt
    // die Obergrenze um g*0,3 dB (SpectrumWidget.h wfBlackLevelOffsetDb /
    // wfColorGainOffsetDb). Hier relativ zu Longpaths Grundwerten, damit
    // 45/104 genau die bisherige Spanne ergibt. Mindestens 6 dB (kWfMinSpanDb).
    lo += (ANZEIGE_GRUND.black - anzeigeOpt.black) * 0.4;
    hi -= (anzeigeOpt.gain - ANZEIGE_GRUND.gain) * 0.3;
    if (hi - lo < 6) { hi = lo + 6; }
  }
  return [lo, hi];
}
function rampe(t) {
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  const S = rampeStops;
  for (let i = 1; i < S.length; i++) {
    if (t <= S[i][0]) {
      const [a, ca] = S[i - 1], [b, cb] = S[i], k = (t - a) / (b - a);
      return [ca[0] + (cb[0]-ca[0])*k, ca[1] + (cb[1]-ca[1])*k, ca[2] + (cb[2]-ca[2])*k];
    }
  }
  return [242, 242, 236];
}

let zeile = wfCtx.createImageData(wf.width, 1);
const wfPuff = document.createElement('canvas');
wfPuff.width = wf.width; wfPuff.height = wf.height;
const wfPuffCtx = wfPuff.getContext('2d');

let letzteIq = 0;
let neueZeilen = 0;      // vom Datenstrom gefuellt, von der Zeichenschleife geleert
let wfTeilZaehler = 0;   // fuer WF Rate

// ── Den Wasserfall leeren (2026-10-01) ──────────────────────────────────────
//
// Der Wasserfall ist eine Historie: jede Zeile ist ein Augenblick von
// frueher. Nach einem Frequenzsprung zeigt diese Historie ein Band, auf dem
// man gar nicht mehr steht — sie ist nicht veraltet, sondern FALSCH, und sie
// braucht eine halbe Minute, bis sie nach oben herausgewandert ist.
//
// Betreiber am 2026-10-01: "der wasserfall unten springt nicht sofort auf
// die frequenz". Darauf hin wurde beim Sprung GELOESCHT — und am selben
// Abend kam die Gegenbeschwerde: "jede frequenzaenderung loescht unten den
// panadapter und er laedt wieder neu … man sollte immer etwas sehen".
//
// Beides stimmt, und beides zusammen ergibt die richtige Loesung: Die
// Historie ist nicht wertlos, sie steht nur an der falschen Stelle. Ein
// Pult schiebt sie darum seitlich mit, statt sie wegzuwerfen — ein Traeger
// bleibt dabei unter sich selbst stehen, und man sieht ununterbrochen
// etwas. Nur wo die Zeilen wirklich nichts mehr bedeuten (anderes Band,
// andere Bandbreite), wird eine Trennlinie gezogen statt das Bild
// geleert: oberhalb das Neue, unterhalb das Alte, und der Schnitt
// wandert in ein paar Sekunden von selbst hinaus.

function wasserfallLeeren() {
  mittelNeu = true;   // die Mittelung gehoert zur alten Frequenz
  try {
    wfCtx.fillStyle = WF_BG;
    wfCtx.fillRect(0, 0, wf.width, wf.height);
    wfDreck = true; wfLeer = true;
  } catch (e) { /* vor dem ersten Zeichnen */ }
  ringLeeren();
  neueZeilen = 0;
}

/** Hertz je Bildpunkt des Wasserfalls — eine Stelle, damit Schieben und
 *  Skalieren nicht auseinanderlaufen. */
function hzProPunkt() {
  const spanne = bildSpanneHz(192000);
  return spanne / wf.width;
}

/** Schiebt die Historie um die Frequenzaenderung zur Seite.
 *
 *  Steigt die Mittenfrequenz um dHz, wandert ein fester Sender im Bild nach
 *  LINKS — darum das Minus. Der frei werdende Rand wird dunkel gefuellt:
 *  dort ist nichts bekannt, und eine Wiederholung waere gelogen.
 *
 *  Weiter als die Bildbreite hat das Schieben keinen Sinn, dann ueberlappt
 *  nichts mehr; in dem Fall ein Schnitt. */
function wasserfallSchieben(dHz) {
  mittelNeu = true;   // die Mittelung gehoert zur alten Frequenz
  if (!dHz) { return; }
  const dx = Math.round(-dHz / hzProPunkt());
  if (dx === 0) { return; }
  if (Math.abs(dx) >= wf.width) { wasserfallSchnitt(); return; }
  try {
    // Ueber den Zwischenpuffer, wie beim Zeilenschub: ein Canvas, der sich
    // selbst als Quelle zeichnet, schiebt nicht verlaesslich.
    wfPuffCtx.clearRect(0, 0, wf.width, wf.height);
    wfPuffCtx.drawImage(wf, 0, 0);
    wfCtx.fillStyle = WF_BG;
    wfCtx.fillRect(0, 0, wf.width, wf.height);
    wfCtx.drawImage(wfPuff, dx, 0);
    if (wfRing) {
      // Die Historie steht genauso falsch wie das sichtbare Bild.
      const tmp = document.createElement('canvas');
      tmp.width = wfRing.width; tmp.height = WF_RING;
      tmp.getContext('2d').drawImage(wfRing, 0, 0);
      wfRingCtx.fillStyle = WF_BG; wfRingCtx.fillRect(0, 0, wfRing.width, WF_RING);
      wfRingCtx.drawImage(tmp, dx, 0);
    }
    wfDreck = true;
  } catch (e) { /* vor dem ersten Zeichnen */ }
}

/** Haelt den Wasserfall unter der Frequenz fest, egal wer sie geaendert hat.
 *
 *  Vier Stellen schoben die Historie frueher selbst — Tipp, Wisch, Band,
 *  Zoom. Das deckte aber nur die eigenen Bedienungen ab: dreht der Operator
 *  am Pult oder an einem anderen Client, kommt die neue Frequenz ueber den
 *  Draht herein, und davon erfuhr der Wasserfall nichts. Darum hier EINE
 *  Stelle, die im Zeichentakt die Mitte vergleicht; sie faengt jede
 *  Aenderung, ganz gleich woher sie kam. */
let letzteMitteHz = null;
function mitteVerfolgen() {
  // Die BILDmitte (dds:), nicht die Abstimmfrequenz (2026-11-30). Bei
  // Longpath ist das dasselbe -- es fuehrt die Mitte der Abstimmung nach.
  // Die Flex nicht: ihre Mitte steht, und die Bruecke rueckt sie nur ab und
  // zu nach. Mit der Abstimmfrequenz schob die App den Wasserfall bei jedem
  // Schritt, obwohl das Bild stand, und schnitt ihn bei groesseren Spruengen
  // ganz ab. Betreiber: „sobald ich ein bisschen nach rechts und links drehe
  // verschwindet immer kurz das bild". Ohne dds: bleibt es bei der
  // Abstimmfrequenz.
  const v = link.st.vfo[state.trx];
  const d = link.st.dds ? link.st.dds[state.trx] : null;
  const jetzt = d || (v ? v[0] : null);
  if (jetzt === null) { return; }
  if (letzteMitteHz === null) { letzteMitteHz = jetzt; return; }
  if (jetzt === letzteMitteHz) { return; }
  wasserfallSchieben(jetzt - letzteMitteHz);
  letzteMitteHz = jetzt;
  // Der Ausschnitt hat sich verschoben: die alten Spotmarken sitzen jetzt
  // falsch, und was vorher ausserhalb lag, kann hereingekommen sein. Nicht
  // sofort nachfragen -- beim Drehen des Knopfes kaeme sonst je
  // Zwischenstand eine eigene Liste.
  spotsBaldHolen();
}

/** Zieht eine Trennlinie statt zu loeschen: oben das Neue, unten das Alte.
 *
 *  Fuer Bandwechsel und Zoom — dort deckt dieselbe Zeile danach etwas
 *  voellig anderes ab, und Schieben hilft nicht. Die Linie sagt, wo der
 *  Schnitt liegt, und das Bild bleibt sichtbar, bis das Alte unten
 *  herausgewandert ist. */
function wasserfallSchnitt() {
  // Das Raumbild ist dieselbe Historie, nur anders gezeigt: was fuer den
  // Wasserfall ein Schnitt ist, ist fuer das Raumbild einer.
  if (raumbild) { raumbild.leeren(); }
  try {
    wfCtx.fillStyle = 'rgba(216,165,95,.55)';   // Bernstein, wie alles Gemessene
    wfCtx.fillRect(0, 0, wf.width, 2);
    if (wfRing) {
      wfRingCtx.fillStyle = 'rgba(216,165,95,.55)';
      wfRingCtx.fillRect(0, ringKopf, wf.width, 1);
    }
    wfDreck = true;
  } catch (e) { /* vor dem ersten Zeichnen */ }
}
link.addEventListener('iq', (e) => {
  const v = e.detail.vals;
  if (v.length < N * 2) return;
  letzteIq = performance.now();
  // Hoechstens 25 Zeilen je Sekunde: darueber sieht das Auge ohnehin nichts,
  // und ein Schub aus dem Netz soll den Wasserfall nicht durchreissen.
  if (neueZeilen < 3) neueZeilen++;
  fft.spectrum(v.subarray(v.length - N * 2), spec);
  // Traegheit wie am Pult: das Bild soll nicht flackern.
  for (let i = 0; i < N; i++) {
    glatt[i] = hatSpektrum ? glatt[i] * 0.6 + spec[i] * 0.4 : spec[i];
  }
  hatSpektrum = true;
});

/** Frequenzskala unter dem Spektrum (Notebook, wie Longpath). */
// Runde 52: Teilung wie SpectrumWidget::frequenzSchritt -- Treppe 5/10/25/
// 50 kHz nach der Spanne, dann die Leiter hinauf, bis die Marken mindestens
// 55 Punkte auseinander stehen -- und freqScaleLabel: so viele Stellen, wie
// der Schritt braucht (5 kHz -> 14.055, 10 kHz -> 14.06).
function lpFreqSchritt(spanneHz, breitePx) {
  let st = spanneHz > 500000 ? 50000 : spanneHz < 50000 ? 5000 : spanneHz < 100000 ? 10000 : 25000;
  if (!(spanneHz > 0) || !(breitePx > 0)) { return st; }
  for (const s of [5e3, 10e3, 25e3, 50e3, 100e3, 250e3, 500e3, 1e6, 2.5e6, 5e6, 10e6]) {
    if (s < st) { continue; }
    st = s;
    if (breitePx * s / spanneHz >= 55) { break; }
  }
  return st;
}
function lpFreqDez(schrittHz) {
  let d = 1;
  while (d < 6) { const v = schrittHz / 1e6 * 10 ** d; if (Math.abs(v - Math.round(v)) < 1e-6) { break; } d++; }
  return d;
}
function frequenzSkala(W, y0, h) {
  const mitte = link.st.dds[state.trx];
  const spanne = bildSpanneHz(0);
  // SpectrumWidget: Trennbalken 4 px #304050, darunter die Skala 28 px in
  // kBadgeInfoBg #161e27, Zahlen 11 px mittig, ohne Teilstriche.
  panCtx.fillStyle = '#304050'; panCtx.fillRect(0, y0, W, 4);
  panCtx.fillStyle = '#161e27'; panCtx.fillRect(0, y0 + 4, W, h - 4);
  if (!mitte || !(spanne > 0)) { return; }
  const schritte = [500, 1000, 2000, 2500, 5000, 10000, 20000, 25000, 50000];
  const nbS = istNb();
  // Am Notebook wie am Mac: Teilung nach frequenzSchritt ueber die Breite
  // links vom S-Streifen (freqRect endet dort), Stellen nach freqScaleLabel.
  const A = nbS ? W - STREIFEN_B : W;   // Runde 54: Achse wie freqRect
  const schritt = nbS ? lpFreqSchritt(spanne, A) : (schritte.find((st) => spanne / st <= 9) || 100000);
  const von = mitte - spanne / 2;
  // Runde 97: wie drawFreqScale -- Systemschrift 11 px im NORMALEN Gewicht
  // (QPainter-Schrift des Widgets, nur setPixelSize), Farbe m_gridTextColor
  // = kSpectrumGridText #9aa0a8 (auch Martins DisplayGridTextColor). Vorher
  // halbfett #a6b0ba -- gegen ein Qt-Render derselben Zeile sichtbar zu fett.
  panCtx.font = '400 11px -apple-system,system-ui,sans-serif';
  panCtx.textAlign = 'center';
  panCtx.textBaseline = 'middle';
  panCtx.fillStyle = '#9aa0a8';
  const rechtsFrei = Math.min(A, W - (wfRing ? liveKnopfRechteck(W, y0).w + 6 : 0));   // nicht unter LIVE
  for (let f = Math.ceil(von / schritt) * schritt; f <= von + spanne; f += schritt) {
    const x = Math.round((f - von) / spanne * A);
    const dez = nbS ? lpFreqDez(schritt) : (schritt < 1000 ? 4 : 3);
    const t = (f / 1e6).toFixed(dez), hb = panCtx.measureText(t).width / 2;
    // Nur ganz oder gar nicht (drawFreqScale): keine halben Zahlen am Rand.
    if (x - hb >= 0 && x + hb <= rechtsFrei) { panCtx.fillText(t, x, y0 + 4 + (h - 4) / 2 + 1); }
  }
  panCtx.textBaseline = 'alphabetic';
  panCtx.textAlign = 'left';
}

/**
 * Bandplan-Leiste unten im Panadapter, nach SpectrumWidget::drawBandPlan:
 * Hoehe Schrift + 4 (BandPlanFontSize 6 -> 10 px), Abschnittsfarbe mit
 * kAppBg gemischt (Lizenz leer -> 0,5), links je ein Trennstrich in
 * kBorderSubtle, Beschriftung weiss fett, wenn der Abschnitt breiter als
 * 20 px ist; weisse Merkpunkte (r = 4), nicht unter einer Schrift und nicht
 * naeher als 9 px beieinander. Durchlass::bandplanTextX fuer die Lage.
 */
// ── Spots am Notebook wie am Mac (2026-12-03) ──────────────────────────
//
// Nach `SpectrumWidget::drawSpotMarkers`: Rufzeichen fett in
// `SpotFontSize` (16), die erste Reihe bei `SpotsStartingHeightPercentage`
// (50 %) der Kurvenflaeche, hoechstens `SpotsMaxLevel` (3) Reihen; eine
// Beschriftung, die eine andere beruehrt, rutscht eine Reihe tiefer. Die
// gepunktete Linie (DotLine, Deckung 120/255) laeuft von der Beschriftung
// NACH UNTEN bis an den Rand der Kurve. Kein Kasten dahinter -- am Mac
// steht die Schrift frei. Was in drei Reihen keinen Platz findet, kommt wie
// am Mac in ein Abzeichen "+N" (je 40 px gesammelt) unter der letzten Reihe.
const NB_SPANNE_DB = 95;   // Martins DisplayGridMax - DisplayGridMin
const NB_GRID_MIN_DBM = -116.17;   // Martins DisplayGridMin (Decke -21.17)
// ▲▼ oben rechts im Panadapter (2026-12-03) wie am Mac
// (SpectrumWidget.cpp, Pfeilreihe des dBm-Streifens): ▲ hebt die Decke um
// 10 dB, ▼ senkt sie, der Boden bleibt; mindestens 10 dB. Wer einmal
// gedrueckt hat, stellt die Decke selbst -- ein starker Traeger hebt sie
// dann nicht mehr an (am Mac auch nicht). Gemerkt im Browser.
let nbDeckeDb = (() => { try { return Number(localStorage.getItem('handfunke.nbSpanne')) || 0; }
                         catch (e) { return 0; } })();   // 0 = noch nie gedrueckt
function nbDecke(d) {
  nbDeckeDb = Math.max(10, (nbDeckeDb || NB_SPANNE_DB) + d);
  try { localStorage.setItem('handfunke.nbSpanne', String(nbDeckeDb)); } catch (e) {}
  zeichneBild();
}
// Runde 56: Shift+Rad schiebt den ganzen Bereich um 5 dB wie m_refLevel am
// Mac (Decke -160..+20 dBm, der Boden wandert mit). Gemerkt im Browser.
let nbVersatzDb = (() => { try { return Number(localStorage.getItem('handfunke.nbVersatz')) || 0; }
                           catch (e) { return 0; } })();
function nbVersatz(d, merken = true) {
  const decke = NB_GRID_MIN_DBM + nbVersatzDb + (nbDeckeDb || NB_SPANNE_DB);
  const neu = Math.max(-160, Math.min(20, decke + d));
  nbVersatzDb += neu - decke;
  if (merken) { try { localStorage.setItem('handfunke.nbVersatz', String(nbVersatzDb)); } catch (e) {} }
  zeichneBild();
}
const SPOT_SCHRIFT = 16, SPOT_START = 0.5, SPOT_REIHEN = 3;
let dbmStreifen = null;   // Runde 40, siehe den S-Streifen
function spotsWieAmMac(W, H) {
  const c = panCtx;
  c.font = `bold ${SPOT_SCHRIFT}px -apple-system,system-ui,sans-serif`;
  c.textAlign = 'center';
  const ober = Math.ceil(c.measureText('DC7LR').actualBoundingBoxAscent || SPOT_SCHRIFT * 0.72);
  const th = Math.ceil(SPOT_SCHRIFT * 1.2) + 2;
  const startY = Math.round(H * SPOT_START);
  const maxUnten = startY + th * SPOT_REIHEN;
  const unten = H - BP_HOEHE;
  const schneidet = (r, q) => r.x < q.x + q.b && q.x < r.x + r.b && r.y < q.y + q.h && q.y < r.y + r.h;
  const gesetzt = [], ueber = new Map();
  spotGruppen = [];
  for (const m of spotMarken) {
    if (ft8MarkiertIst(m.ruf)) { continue; }
    const b = c.measureText(m.ruf).width + 6;
    const r = { x: m.x - b / 2, y: startY, b, h: th };
    for (let q = gesetzt.find((g) => schneidet(r, g)); q; q = gesetzt.find((g) => schneidet(r, g))) {
      r.y = q.y + q.h;   // Qt: moveTop(r.bottom() + 1), bottom = top + h - 1
    }
    if (r.y + r.h > maxUnten) {
      const fach = Math.floor(m.x / 40);
      if (!ueber.has(fach)) { ueber.set(fach, []); }
      ueber.get(fach).push(m);
      continue;
    }
    gesetzt.push(r);
    m.kasten = r;
    // Farbe wie drawSpotMarkers (kommt mit spot_zeile; ohne sie Messing),
    // volle Deckung -- am Mac verblasst ein Spot nicht nach Alter.
    const farbe = m.farbe || '#d8a55f';
    c.globalAlpha = 120 / 255;
    c.strokeStyle = farbe;
    c.lineWidth = 1;
    c.setLineDash([1, 2]);
    c.beginPath();
    c.moveTo(m.x + .5, unten);
    c.lineTo(m.x + .5, r.y + r.h);
    c.stroke();
    c.setLineDash([]);
    c.globalAlpha = 1;
    // Pille: IsSpotsOverrideBackgroundColorsEnabled (Vorgabe True),
    // SpotsOverrideBgColor #0a0a14, SpotsBackgroundOpacity 48 %.
    c.fillStyle = `rgba(10,10,20,${(Math.floor(48 * 255 / 100) / 255).toFixed(3)})`;
    c.beginPath(); c.roundRect(r.x, r.y, r.b, r.h, 3); c.fill();
    if (spotListeHover && spotListeHover === m.ruf + '@' + m.hz) {
      // Zeile in der Spot List unter der Maus (Runde 63), vor dem Text.
      c.save(); c.globalAlpha = 1;
      c.strokeStyle = 'rgba(255,255,0,' + (220 / 255).toFixed(3) + ')'; c.lineWidth = 2;
      c.beginPath(); c.roundRect(r.x - 2, r.y - 2, r.b + 4, r.h + 4, 4); c.stroke();
      c.restore();
    }
    c.fillStyle = farbe;
    c.fillText(m.ruf, m.x, r.y + (th + ober) / 2 - 1);
  }
  c.globalAlpha = 1;
  if (ueber.size) {
    c.font = `bold ${SPOT_SCHRIFT - 2}px -apple-system,system-ui,sans-serif`;
    const oberB = Math.ceil(c.measureText('+9').actualBoundingBoxAscent || 10);
    for (const liste of ueber.values()) {
      const x = liste.reduce((s, m) => s + m.x, 0) / liste.length;
      const t = `+${liste.length}`;
      const r = { x: 0, y: maxUnten + 2, b: c.measureText(t).width + 10, h: th };
      r.x = x - r.b / 2;
      for (const q of gesetzt) { if (schneidet(r, q)) { r.x = q.x + q.b + 3; } }
      gesetzt.push(r);
      spotGruppen.push({ kasten: r, spots: liste });
      c.fillStyle = 'rgba(48,80,112,0.78)';
      c.beginPath();
      c.roundRect(r.x, r.y, r.b, r.h, 3);
      c.fill();
      c.fillStyle = '#d8a55f';
      c.fillText(t, r.x + r.b / 2, r.y + (th + oberB) / 2 - 1);
    }
  }
}

const BP_SCHRIFT = 6, BP_HOEHE = BP_SCHRIFT + 4;
function bandplanLeiste(W, yUnten) {
  const mitte = link.st.dds[state.trx];
  const spanne = bildSpanneHz(0);
  if (!mitte || !(spanne > 0)) { return; }
  const vonMhz = (mitte - spanne / 2) / 1e6, bisMhz = (mitte + spanne / 2) / 1e6;
  const xVon = (mhz) => Math.round((mhz - vonMhz) / (bisMhz - vonMhz) * W);
  const y0 = yUnten - BP_HOEHE;
  const punktX = [];
  for (const [mhz] of BP_PUNKTE) { if (mhz >= vonMhz && mhz <= bisMhz) { punktX.push(xVon(mhz)); } }
  const verdeckt = punktX.map(() => false);
  const c = panCtx;
  c.font = `bold ${BP_SCHRIFT}px -apple-system,system-ui,sans-serif`;
  c.textBaseline = 'middle';
  const textX = (x1, x2, tw) => {
    for (const k of [Math.trunc((x1 + x2 - tw) / 2), x1 + 4, x2 - 4 - tw]) {
      if (k < x1 + 2 || k + tw > x2 - 2) { continue; }
      if (!punktX.some((px) => px + 6 > k && px - 6 < k + tw)) { return k; }
    }
    return -1;
  };
  for (const [lo, hi, text, lic, farbe] of BP_ABSCHNITTE) {
    if (hi <= vonMhz || lo >= bisMhz) { continue; }
    const x1 = xVon(Math.max(lo, vonMhz)), x2 = xVon(Math.min(hi, bisMhz));
    if (x2 <= x1) { continue; }
    const b = lic === 'E' ? 0.2 : lic === 'E,G' ? 0.4 : lic.includes('T') ? 0.6 : lic === '' ? 0.5 : 0.6;
    const r = parseInt(farbe.slice(1, 3), 16), g = parseInt(farbe.slice(3, 5), 16), bl = parseInt(farbe.slice(5, 7), 16);
    c.fillStyle = `rgb(${Math.round(r * b + 8 * (1 - b))},${Math.round(g * b + 8 * (1 - b))},${Math.round(bl * b + 10 * (1 - b))})`;
    c.fillRect(x1, y0, x2 - x1, BP_HOEHE);
    c.fillStyle = 'rgba(31,31,35,' + (200 / 255).toFixed(3) + ')';
    c.fillRect(x1, y0, 1, BP_HOEHE);
    if (x2 - x1 > 20) {
      const tw = c.measureText(text).width;
      const lx = textX(x1, x2, tw);
      c.fillStyle = '#fff';
      if (lx >= 0) {
        c.fillText(text, lx, y0 + BP_HOEHE / 2);
      } else {
        const tl = (x1 + x2 - tw) / 2;
        c.fillText(text, tl, y0 + BP_HOEHE / 2);
        punktX.forEach((px, i) => { if (px + 6 > tl && px - 6 < tl + tw) { verdeckt[i] = true; } });
      }
    }
  }
  c.fillStyle = '#fff';
  let letzter = -1000;
  punktX.forEach((px, i) => {
    if (verdeckt[i] || Math.abs(px - letzter) < 9) { return; }
    c.beginPath(); c.arc(px, y0 + BP_HOEHE / 2, 4, 0, Math.PI * 2); c.fill();
    letzter = px;
  });
  c.textBaseline = 'alphabetic';
}

/**
 * „Peak: -43.0 dBm @ 7.1750 MHz" wie am Mac (SpectrumWidget
 * setShowPeakValueOverlay + drawTextOverlay; Martins Einstellung:
 * DisplayShowPeakValueOverlay=True, Position 3 = unten rechts, Farbe
 * DodgerBlue, alle 500 ms neu). Grund #101520 mit Alpha 180, 11 px fett,
 * Polster 6, Rand 6. Nur wenn das Spektrum vom Server kommt -- nur dann sind
 * die Werte dBm; die eigene FFT als Rueckfall hat keine Eichung.
 */
let peakText = '', peakZeit = 0;
function peakAnzeige(W, H, werte) {
  if (!state.hatSpektrumstrom) { peakText = ''; return; }
  const jetzt = performance.now();
  if (jetzt - peakZeit >= 500) {
    peakZeit = jetzt;
    const mitte = link.st.dds[state.trx], spanne = bildSpanneHz(0);
    let m = -Infinity, px = 0;
    for (let i = 0; i < werte.length; i++) { if (werte[i] > m) { m = werte[i]; px = i; } }
    peakText = (mitte && spanne > 0 && isFinite(m))
      ? 'Peak: ' + m.toFixed(1) + ' dBm @ '
        + ((mitte - spanne / 2 + px * spanne / Math.max(1, werte.length - 1)) / 1e6).toFixed(4) + ' MHz'
      : '';
  }
  if (!peakText) { return; }
  const c = panCtx;
  c.font = 'bold 11px -apple-system,system-ui,sans-serif';
  const pad = 6, rand = 6, tw = c.measureText(peakText).width + pad * 2, th = 13 + pad;
  // Rechts endet das Feld vor dem dBm-Streifen (36 px, kDbmStripW) wie am
  // Mac; bis 03.12. lag es ueber der Marke „S1" (Bild von der Flex).
  const x = W - tw, yy = H - th - rand;   // W = Achse (Runde 54)
  c.fillStyle = 'rgba(16,21,32,' + (180 / 255).toFixed(3) + ')';
  c.fillRect(x, yy, tw, th);
  c.fillStyle = '#1e90ff';
  c.textBaseline = 'middle';
  c.fillText(peakText, x + pad, yy + th / 2);
  c.textBaseline = 'alphabetic';
}

// ── Lupe am Notebook wie am Mac (2026-12-03) ────────────────────────────
//
// Nach SpectrumWidget::fuehreLupeNach / paintDurchlassLupe und
// Durchlass.cpp: ±10 kHz (kLupeHalbHz) um den VFO aus denselben Werten wie
// das Hauptbild, je Bild geglaettet (0,85 alt + 0,15 neu); eigener
// Hoehenmassstab: unten Median - 6 dB, oben Spitze + 4 dB, mindestens 30 dB,
// nach oben schnell (0,5), nach unten langsam (0,05), Boden 0,1. Kasten auf
// der vom VFO abgewandten Seite, 28 px unter der Oberkante, hoechstens
// 420 x 170 (40 % / 42 %), Panelverlauf #17171b -> #0e0e10, Rand kBorder,
// Ecken 10. Ein/aus mit „MAG" im Kopf (body.lupe).
const LUPE_HALB_HZ = 10000;
let lupeGlatt = null, lupeErster = -1, lupeHoehe = null;
function lupeNachfuehren(quelle) {
  if (!istNb() || !document.body.classList.contains('lupe')) { lupeGlatt = null; return null; }
  const mitte = link.st.dds[state.trx], spanne = bildSpanneHz(0), M = quelle.length;
  const vfo = link.st.vfo[state.trx] ? link.st.vfo[state.trx][0] : 0;
  if (!mitte || !vfo || !(spanne > 0) || M < 8) { return null; }
  const binHz = spanne / M, unten = mitte - spanne / 2;
  const erster = Math.max(0, Math.floor((vfo - LUPE_HALB_HZ - unten) / binHz));
  const letzter = Math.min(M - 1, Math.ceil((vfo + LUPE_HALB_HZ - unten) / binHz) - 1);
  const m = letzter - erster + 1;
  if (m < 3) { return null; }
  const neu = !lupeGlatt || lupeErster !== erster || lupeGlatt.length !== m;
  if (neu) { lupeGlatt = new Float32Array(m); lupeErster = erster; }
  for (let k = 0; k < m; k++) {
    const roh = quelle[erster + k];
    lupeGlatt[k] = neu ? roh : 0.85 * lupeGlatt[k] + 0.15 * roh;
  }
  const s = Float32Array.from(lupeGlatt).sort();
  const boden = s[Math.floor(m / 2)], spitzeL = s[m - 1];
  const zu = boden - 6, zo = Math.max(spitzeL + 4, zu + 30);
  if (neu || !lupeHoehe) { lupeHoehe = { u: zu, o: zo }; }
  else {
    const u = lupeHoehe.u + 0.10 * (zu - lupeHoehe.u);
    const k = zo > lupeHoehe.o ? 0.5 : 0.05;
    lupeHoehe = { u, o: Math.max(lupeHoehe.o + k * (zo - lupeHoehe.o), u + 30) };
  }
  return { vfo, binHz, unten, erster, m };
}
function lupeZeichnen(W, H, l) {
  if (!l || !lupeGlatt) { return; }
  const h = Math.min(170, (H - BP_HOEHE) * 0.42), w = Math.min(420, W * 0.40);
  if (h < 60 || w < 160) { return; }
  const von = l.vfo - LUPE_HALB_HZ, bis = l.vfo + LUPE_HALB_HZ;
  const xVfoBild = (l.vfo - l.unten) / bildSpanneHz(0) * W;
  const links = xVfoBild > W / 2;
  const rx = links ? 12 : W - w - 12;   // W = Achse, endet vor dem dBm-Streifen
  // Rechts oben liegt der Feinschritt-Kasten (HTML ueber dem Bild); die
  // Lupe rueckt dort unter ihn, statt verdeckt zu werden. Gelesen, nicht
  // angenommen -- wie bei den Spots am Handy.
  let ry = 28;
  if (!links) {
    const rPan = pan.getBoundingClientRect(), fs = document.querySelector('.feinschritt');
    const rr = fs ? fs.getBoundingClientRect() : null;
    if (rPan.height && rr && rr.height) { ry = Math.max(ry, (rr.bottom - rPan.top) * panHoehe / rPan.height + 6); }
  }
  // Nicht in die erste Spot-Reihe (SPOT_START, halbe Hoehe) hinein: rutscht
  // die Lupe unter den Feinschritt, wird sie eben niedriger.
  const hh = Math.min(h, H - BP_HOEHE - ry - 4, H * SPOT_START - ry - 4);
  if (hh < 60) { return; }
  const c = panCtx;
  c.save();
  const g = c.createLinearGradient(0, ry, 0, ry + hh);
  g.addColorStop(0, '#17171b'); g.addColorStop(1, '#0e0e10');
  c.fillStyle = g; c.strokeStyle = '#2c2c31'; c.lineWidth = 1;
  c.beginPath(); c.roundRect(rx + .5, ry + .5, w, hh, 10); c.fill(); c.stroke();
  c.font = 'bold 9px -apple-system,system-ui,sans-serif';
  c.fillStyle = '#a6a6ac'; c.textBaseline = 'middle';
  const rechts = (l.binHz < 10 ? l.binHz.toFixed(1) : Math.round(l.binHz)) + ' Hz/bin';
  let kopfL = 'MAGNIFIER ±10 kHz · ' + (l.vfo / 1e6).toFixed(3);
  if (c.measureText(kopfL).width + c.measureText(rechts).width + 12 > w - 20) { kopfL = 'MAGNIFIER ±10 kHz'; }
  c.textAlign = 'left'; c.fillText(kopfL, rx + 10, ry + 11);
  c.textAlign = 'right'; c.fillText(rechts, rx + w - 10, ry + 11);
  c.textAlign = 'left'; c.textBaseline = 'alphabetic';
  const fx = rx + 8, fy = ry + 20, fw = w - 16, fh = hh - 26;
  c.beginPath(); c.rect(fx, fy, fw, fh); c.clip();
  const xVon = (hz) => fx + (hz - von) / (bis - von) * fw;
  const u = lupeHoehe.u, sp = Math.max(1, lupeHoehe.o - lupeHoehe.u);
  const yVon = (db) => fy + fh - Math.max(0, Math.min(1, (db - u) / sp)) * fh;
  c.strokeStyle = 'rgba(138,143,150,.16)';
  for (let a = Math.ceil(u / 10) * 10; a < u + sp; a += 10) {
    const yy = Math.round(yVon(a)) + .5;
    c.beginPath(); c.moveTo(fx, yy); c.lineTo(fx + fw, yy); c.stroke();
  }
  // Durchlass wie im Hauptbild (gleiche Regel fuer die unteren Seitenbaender).
  const f = link.st.filter[state.trx] || [];
  let lo = f[0], hi = f[1];
  if (Number.isFinite(lo) && Number.isFinite(hi) && lo !== hi) {
    if (lo > hi) { const t = lo; lo = hi; hi = t; }
    const md = (link.st.mode[state.trx] || '').toLowerCase();
    if ((md === 'lsb' || md === 'cwl' || md === 'digl') && lo >= 0 && hi >= 0) { const t = -hi; hi = -lo; lo = t; }
    c.fillStyle = 'rgba(0,180,216,.31)';
    const xa = xVon(l.vfo + lo), xe = xVon(l.vfo + hi);
    c.fillRect(xa, fy, xe - xa, fh);
  }
  const m = lupeGlatt.length, spalten = Math.floor(fw), pkt = [];
  if (m > spalten) {
    for (let s = 0; s < spalten; s++) {
      const k0 = Math.floor(s * m / spalten), k1 = Math.max(k0 + 1, Math.floor((s + 1) * m / spalten));
      let v = lupeGlatt[k0];
      for (let k = k0 + 1; k < k1 && k < m; k++) { v = Math.max(v, lupeGlatt[k]); }
      pkt.push([fx + s + .5, yVon(v)]);
    }
  } else {
    for (let k = 0; k < m; k++) { pkt.push([xVon(l.unten + (l.erster + k + 0.5) * l.binHz), yVon(lupeGlatt[k])]); }
  }
  c.beginPath();
  pkt.forEach(([x, yy], i) => (i ? c.lineTo(x, yy) : c.moveTo(x, yy)));
  c.lineTo(pkt[pkt.length - 1][0], fy + fh); c.lineTo(pkt[0][0], fy + fh); c.closePath();
  c.fillStyle = 'rgba(194,146,79,' + (70 / 255).toFixed(3) + ')'; c.fill();
  c.beginPath();
  pkt.forEach(([x, yy], i) => (i ? c.lineTo(x, yy) : c.moveTo(x, yy)));
  c.strokeStyle = 'rgba(194,146,79,' + (230 / 255).toFixed(3) + ')'; c.stroke();
  const xv = Math.round(xVon(l.vfo)) + .5;
  c.strokeStyle = 'rgba(0,180,216,' + (220 / 255).toFixed(3) + ')';
  c.beginPath(); c.moveTo(xv, fy); c.lineTo(xv, fy + fh); c.stroke();
  c.restore();
}

const PEAK_HALT_MS = 1000;
let peakHalt = null, peakHaltZeit = 0, peakHaltBild = '';
function zeichneBild() {
  // Runde 54: W ist die Frequenzachse (am Notebook 36 px schmaler als das
  // Feld, siehe achseBreite), WV die volle Breite fuer Grund und Streifen.
  const WV = panBreite, W = achseBreite();
  // Notebook: unten im Panadapter die Frequenzskala wie in Longpath; die
  // Kurve endet darueber.
  const nb = istNb();
  // Ueberall Longpaths Default-Rampe mit Rot oben (2026-12-02, Betreiber:
  // „das rot im wasserfall usw. geht auch ab"). Vorher nur am Notebook.
  rampeStops = nb ? SCHEMEN[anzeigeOpt.schema] : STOPS_NB;
  const SKALA = nb ? 32 : 0;   // Trennbalken 4 + Skala 28 (kDividerH, kFreqScaleH)
  const H = panHoehe - SKALA;
  panCtx.setTransform(anzDpr, 0, 0, anzDpr, 0, 0);

  // Ohne Gerät kommt kein I/Q. Das muss dastehen, statt dass der Bediener
  // vor einer leeren Fläche sitzt und rät, ob die Verbindung hängt oder die
  // Station schweigt — am Telefon sieht man den Unterschied sonst nicht.
  const still = !hatSpektrum || (performance.now() - letzteIq > 2000);
  if (still) {
    state.hatSpektrumstrom = false;
    // Auch den gemessenen Rauschabstand vergessen. Er ist geglaettet
    // (0,9/0,1) und braeuchte sonst nach dem Wiederkommen rund zwei Sekunden,
    // um sich vom alten Wert zu loesen — in denen die Fusszeile den Hinweis
    // "nur rauschen" zeigen koennte, waehrend laengst Stationen da sind, oder
    // umgekehrt. Eine Messung, die niemand mehr vornimmt, gehoert verworfen
    // und nicht fortgeschrieben; dieselbe Regel wie beim S-Meter.
    state.hfAbstand = null;
    state.wfBoden = null; wfPixBoden = null;
  }
  if (still) {
    panCtx.fillStyle = PAN_BG; panCtx.fillRect(0, 0, WV, H);
    wfCtx.fillStyle = WF_BG;  wfCtx.fillRect(0, 0, wf.width, wf.height);
    panCtx.fillStyle = '#7e7e85';
    panCtx.font = '11px -apple-system,system-ui,sans-serif';
    panCtx.textAlign = 'center';
    panCtx.fillText(link.ready ? 'kein Funkgerät verbunden' : 'warte auf Longpath…',
                    WV / 2, H / 2 + 4);
    panCtx.textAlign = 'left';
    hatSpektrum = false;
    wfZeigen();
    return;
  }

  // Selbsttaetige Hoehenlage: der Boden auf das 10. Hundertstel, die Decke
  // ueber die Spitze. Sonst muesste der Bediener am Handy Regler suchen.
  // Zwei Quellen, ein Bild: kommt das Spektrum fertig vom Server, ist es
  // schon auf unsere Breite verdichtet; rechnen wir selbst, liegen hier die
  // eigenen FFT-Bins. Die Wahl muss VOR der Höhenlage stehen — sie rechnet
  // schon damit.
  const quelle = state.hatSpektrumstrom ? specServer : glatt;
  const M = quelle.length;
  if (M === 0) { return; }

  // Boden aus dem Mittelwert (das Grundrauschen), Decke aus der Spitze —
  // nicht Minimum/Maximum, sonst bestimmt ein einzelner Einbruch den Boden.
  let summe = 0, max = -Infinity;
  for (let i = 0; i < M; i++) { summe += quelle[i]; if (quelle[i] > max) max = quelle[i]; }
  const min = summe / M;
  // Notebook wie am Mac (2026-12-03, Bild von der Flex: Kurve zappelt ueber
  // die ganze Hoehe, rechts steht nur „S3"): Martins Raster zeigt fest
  // 95 dB (DisplayGridMin -116.17 … DisplayGridMax -21.17). Hier dieselbe
  // Spanne; der Boden folgt dem Rauschen, das wie am Bild vom 30.11. im
  // unteren Sechstel liegt. Ein Traeger ueber der Decke hebt sie an.
  //
  // 2026-12-04: seit Runde 26 gemittelt wie am Mac, liegen die Pegel auf
  // dessen Hoehe (Rauschen S4-S5 an der Flex). Darum jetzt FEST wie dort:
  // Boden DisplayGridMin, Decke DisplayGridMax, ein Traeger hebt sie nicht.
  // ▲▼ stellen die Decke wie bisher. Nur mit dBm vom Server -- die eigene
  // FFT (Rueckfall) ist nicht geeicht und behaelt den wandernden Boden.
  const nbSpanne = istNb() ? (nbDeckeDb || NB_SPANNE_DB) : 0;
  const fest = nbSpanne && state.hatSpektrumstrom;
  const zielLo = fest ? NB_GRID_MIN_DBM + nbVersatzDb : nbSpanne ? min - NB_SPANNE_DB / 6 : min - 6;
  const zielHi = !nbSpanne ? max + 8
    : (fest || nbDeckeDb) ? zielLo + nbSpanne : Math.max(zielLo + nbSpanne, max + 8);
  // Fest (Notebook mit dBm): sofort, wie m_refLevel am Mac -- Ziehen am
  // Streifen, Rad und ▲▼ sollen nicht nachgleiten (Runde 58).
  state.specMin = fest ? zielLo : state.specMin * 0.9 + zielLo * 0.1;
  state.specMax = fest ? zielHi : state.specMax * 0.9 + zielHi * 0.1;
  const lo = state.specMin, hi = Math.max(state.specMax, lo + 20);
  const y = (db) => H - ((db - lo) / (hi - lo)) * H;

  panCtx.fillStyle = PAN_BG; panCtx.fillRect(0, 0, WV, H);
  panCtx.strokeStyle = 'rgba(138,143,150,.16)'; panCtx.lineWidth = 1;
  if (!nb) for (let i = 1; i < 6; i++) { const yy = Math.round(H*i/6)+.5;
    panCtx.beginPath(); panCtx.moveTo(0, yy); panCtx.lineTo(W, yy); panCtx.stroke(); }
  if (!nb) for (let i = 1; i < 8; i++) { const xx = Math.round(W*i/8)+.5;
    panCtx.beginPath(); panCtx.moveTo(xx, 0); panCtx.lineTo(xx, H); panCtx.stroke(); }
  if (nb && anzeigeOpt.grid) {
    // Runde 52, wie SpectrumWidget::drawGrid bei Martins Einstellungen
    // (DisplayGridHairline True, DisplayGridStepDb 0, Farben #8a8f96 mit
    // Deckung 40/40/20): waagrecht alle 10 dB ab dem Boden (5 dB bei
    // hoechstens 50 dB Spanne), senkrecht auf den Marken der Skala und
    // gepunktet auf jedem Fuenftel -- Haarlinien auf Geraetepixel.
    const sw = W, haar = 1 / anzDpr;   // Runde 54: W ist schon die Achse
    const aufPx = (v) => (Math.floor(v * anzDpr) + 0.5) / anzDpr;
    const stDb = (hi - lo) <= 50 ? 5 : 10;
    panCtx.lineWidth = haar;
    panCtx.strokeStyle = 'rgba(138,143,150,' + (40 / 255).toFixed(3) + ')';
    for (let d = lo + stDb; d < hi; d += stDb) {
      const yy = aufPx(y(d));
      panCtx.beginPath(); panCtx.moveTo(0, yy); panCtx.lineTo(sw + 1, yy); panCtx.stroke();
    }
    const mitteG = link.st.dds[state.trx], spG = bildSpanneHz(0);
    if (mitteG && spG > 0) {
      const fs = lpFreqSchritt(spG, sw), vonG = mitteG - spG / 2;   // Schritt wie die Skala
      const senk = (f) => { const xx = aufPx((f - vonG) / spG * W);
        panCtx.beginPath(); panCtx.moveTo(xx, 0); panCtx.lineTo(xx, H + 1); panCtx.stroke(); };
      for (let f = Math.ceil(vonG / fs) * fs; f < vonG + spG; f += fs) { senk(f); }
      panCtx.strokeStyle = 'rgba(138,143,150,' + (20 / 255).toFixed(3) + ')';
      panCtx.setLineDash([1, 2]);
      const ff = fs / 5;
      for (let f = Math.ceil(vonG / ff) * ff; f < vonG + spG; f += ff) { senk(f); }
      panCtx.setLineDash([]);
    }
    panCtx.lineWidth = 1;
  }

  // Auf die Bildpunkte bringen. Kommt das Spektrum fertig vom Server, ist es
  // schon auf unsere Breite verdichtet und das hier streckt nur noch; rechnen
  // wir selbst, verdichtet es 1024 Bins — über den Spitzenwert, sonst
  // rutschen schmale Träger durch.
  // ── Hoehenlage des Wasserfalls: Rauschboden, nicht Mittelwert ──────────
  //
  // Der Wasserfall sass bisher auf `lo`, und `lo` kommt aus dem MITTELWERT
  // des Spektrums. Auf einem belebten Band zieht jeder starke Traeger diesen
  // Mittelwert nach oben; der echte Rauschboden liegt dann darunter, und
  // eine leise Station ein paar dB ueber dem Rauschen landet trotzdem im
  // schwarzen Teil der Rampe. Betreiber am 2026-10-02: "display unten sehr
  // dunkel, sieht man sehr schwer ob eine station hier ist oder nicht".
  //
  // Ein unteres Perzentil trifft das Rauschen auch dann noch, wenn das halbe
  // Band belegt ist — ein Mittelwert nie. Darauf setzt die Rampe auf, und
  // alles darueber bekommt sofort Farbe. 42 dB statt 55 dazu: der laute
  // Traeger darf ruhig ausbrennen, die leise Station muss man sehen.
  const sortiert = Float32Array.from(quelle).sort();
  const p20 = sortiert[Math.floor(M * 0.20)];
  state.wfBoden = (state.wfBoden === null) ? p20 : state.wfBoden * 0.88 + p20 * 0.12;

  // ── Wie weit ragt das Stärkste über das Rauschen? ──────────────────────
  //
  // Weil der Wasserfall jetzt auf dem GEMESSENEN Rauschboden sitzt, malt er
  // auch reines Rauschen bunt und strukturiert. Das ist beim Hören richtig —
  // aber am 2026-10-03 hat der Betreiber daraus geschlossen, es komme HF an,
  // während in Wahrheit die Antenne fehlte: 7 dB Abstand auf 40 m am Morgen.
  // Früher wäre das schwarz geblieben und hätte für sich gesprochen.
  //
  // Also sagt die Seite es jetzt selbst. Geglättet, weil ein einzelnes Bild
  // zappelt und eine flackernde Warnung schlimmer ist als keine.
  const spitzeDb = sortiert[M - 1];
  const abstandJetzt = spitzeDb - p20;
  state.hfAbstand = (state.hfAbstand === null)
      ? abstandJetzt : state.hfAbstand * 0.9 + abstandJetzt * 0.1;

  const spitze = new Float32Array(W);
  if (W > M) {
    // Mehr Bildpunkte als Daten: dazwischen LINEAR interpolieren (wie am Mac),
    // statt Stufen zu zeichnen.
    for (let x = 0; x < W; x++) {
      const p = (x + 0.5) * M / W - 0.5;
      const i0 = Math.max(0, Math.floor(p));
      const i1 = Math.min(M - 1, i0 + 1);
      const t = Math.min(1, Math.max(0, p - i0));
      spitze[x] = quelle[i0] * (1 - t) + quelle[i1] * t;
    }
  } else {
    for (let x = 0; x < W; x++) {
      const von = Math.floor(x * M / W);
      const bis = Math.max(von + 1, Math.floor((x + 1) * M / W));
      let m = -Infinity;
      for (let i = von; i < bis && i < M; i++) if (quelle[i] > m) m = quelle[i];
      spitze[x] = m;
    }
  }

  // Ohne Fuellung, ueberall: Martins Longpath hat DisplayPanFill=False.
  // Bis 2026-12-02 hatten Handy und Tablet eine blaue Fuellung und eine
  // hellblaue Kurve (Betreiber: „fast 1:1 das gleiche wie bei longpath").

  panCtx.beginPath();
  if (nb && M > W) {
    // Notebook (2026-12-03): die Kurve durch ALLE Rohpunkte, nicht durch die
    // auf CSS-Breite verdichteten -- auf dem Retina-Schirm sind das doppelt
    // so viele Geraetepixel, und die feine Zacke des Rauschens bleibt stehen
    // wie am Mac. Strichstaerke 1 wie dort (m_lineWidth 1.0).
    for (let i = 0; i < M; i++) {
      const xx = (i + 0.5) * W / M, yy = y(quelle[i]);
      i ? panCtx.lineTo(xx, yy) : panCtx.moveTo(xx, yy);
    }
  } else {
    for (let x = 0; x < W; x++) {
      const yy = y(spitze[x]);
      x ? panCtx.lineTo(x, yy) : panCtx.moveTo(x, yy);
    }
  }
  // 1.5 -> 1 (Betreiber 2026-11-22: „Linie noch duenner").
  // Notebook: StyleConstants kSpectrumTrace (#c2924f), wie Longpath.
  if (nb) {
    // Runde 61, Martins Einstellungen DisplayTraceHalo / DisplayTraceSoftEdge
    // = True (KurvenStreifen.h): ein Hof in Kurvenfarbe, an der Linie
    // Deckkraft 0,22 (kHofDeckkraft), nach aussen auf 0 in 2,5 Geraete-
    // punkten je dpr (kHofPixel) -- also 3 Punkte je Seite. Drei Striche
    // 6/4/2 breit mit 0,037/0,076/0,078 ergeben dieselbe Rampe in Stufen
    // (0,04 / 0,11 / 0,18 von aussen nach innen).
    panCtx.save();
    panCtx.lineJoin = 'round';
    for (const [b, a] of [[6, 0.037], [4, 0.076], [2, 0.078]]) {
      panCtx.strokeStyle = 'rgba(194,146,79,' + a + ')'; panCtx.lineWidth = b; panCtx.stroke();
    }
    panCtx.restore();
    // Peak Hold (DisplayPeakHoldEnabled True, DisplayPeakHoldResetMs 1000):
    // laufendes Maximum, jede Sekunde neu ab dem jetzigen Bild; Strich
    // 0,75 x Linienbreite, Deckkraft 0,55 (kPeakAlpha), ohne Hof.
    if (state.hatSpektrumstrom) {
      const jetzt = performance.now();
      // Neuer Ausschnitt (Mitte oder Spanne): das alte Maximum gehoert nicht
      // mehr hierher -- sofort neu, nicht erst nach der Sekunde.
      const bildKey = bildMitteHz() + '/' + bildSpanneHz(0);
      if (!peakHalt || peakHalt.length !== M || jetzt - peakHaltZeit >= PEAK_HALT_MS || bildKey !== peakHaltBild) {
        peakHalt = Float32Array.from(quelle); peakHaltZeit = jetzt; peakHaltBild = bildKey;
      } else {
        for (let i = 0; i < M; i++) { if (quelle[i] > peakHalt[i]) { peakHalt[i] = quelle[i]; } }
      }
      // Eigener Pfad: der aktuelle (die Kurve) bleibt fuer Strich und Fuellung stehen.
      const p2 = new Path2D();
      for (let i = 0; i < M; i++) {
        const xx = (i + 0.5) * W / M, yy = y(peakHalt[i]);
        i ? p2.lineTo(xx, yy) : p2.moveTo(xx, yy);
      }
      panCtx.strokeStyle = 'rgba(194,146,79,0.55)'; panCtx.lineWidth = 0.75; panCtx.stroke(p2);
    } else { peakHalt = null; }
  }
  // Kurve mit Deckkraft 0,9 (kTraceAlpha) am Notebook.
  panCtx.strokeStyle = nb ? 'rgba(194,146,79,0.9)' : '#c2924f'; panCtx.lineWidth = 1; panCtx.stroke();
  if (nb && anzeigeOpt.fill > 0) {
    // Fill Alpha wie am Mac: Flaeche unter der Kurve in der Kurvenfarbe.
    panCtx.lineTo(W, H); panCtx.lineTo(0, H); panCtx.closePath();
    panCtx.fillStyle = 'rgba(194,146,79,' + (anzeigeOpt.fill / 100 * 0.5).toFixed(3) + ')';
    panCtx.fill();
  }

  panCtx.fillStyle = '#9aa0a8'; panCtx.font = '9px Menlo,ui-monospace,monospace';
  if (nb) {
    // S-Skala rechts wie in Longpath: S9 = -73 dBm, 6 dB je S-Stufe.
    panCtx.textAlign = 'right';
    // Runde 27 (2026-12-04): als Streifen wie SpectrumWidget::drawDbmScale --
    // kDbmStripW 36 px rechts, Grund kPanelBg mit Deckung 220, je Stufe ein
    // 4-px-Strich am linken Rand (kTextTertiary) und die Beschriftung 6 px
    // daneben in kFontMicro 7 px, S9 in kAmberText, die anderen in
    // kSpectrumGridText. Erst unter der Pfeilreihe (kDbmArrowH 14 + 4), bis
    // 5 px ueber dem Boden; Stufen aus sStufenStriche() bis +60.
    // Runde 40: erst NACH den Spots gezeichnet (unten), wie Longpath --
    // drawDbmScale laeuft dort nach drawSpotMarkers, der Grund deckt also
    // ein Rufzeichen am rechten Rand ab, statt dass es in die Skala ragt.
    dbmStreifen = () => {
      const STREIFEN = STREIFEN_B, sx = WV - STREIFEN;
      panCtx.fillStyle = 'rgba(12,12,14,' + (220 / 255).toFixed(3) + ')';
      panCtx.fillRect(sx, 0, STREIFEN, H);
      panCtx.font = '7px -apple-system,system-ui,sans-serif';
      panCtx.textAlign = 'left'; panCtx.textBaseline = 'middle';
      // Runde 82: „S-units on the scale" (⚙) aus -> dBm-Marken wie
      // drawDbmScale: Schritt adaptiveStepDb(Spanne) = 20/10/5/2 dB.
      let marken = [['S1', -121], ['S3', -109], ['S5', -97], ['S7', -85], ['S9', -73],
                    ['+10', -63], ['+20', -53], ['+40', -33], ['+60', -13]];
      if (!anzeigeOpt.sSkala) {
        const roh = (hi - lo) / 5, st = roh >= 20 ? 20 : roh >= 10 ? 10 : roh >= 5 ? 5 : 2;
        marken = [];
        for (let d = Math.ceil(lo / st) * st; d <= hi; d += st) { marken.push([String(Math.round(d)), d]); }
      }
      for (const [t, db] of marken) {
        const yy = Math.round(y(db)) + 0.5;
        if (yy < 14 + 4 || yy > H - 5) { continue; }
        panCtx.strokeStyle = '#909096'; panCtx.lineWidth = 1;
        panCtx.beginPath(); panCtx.moveTo(sx, yy); panCtx.lineTo(sx + 4, yy); panCtx.stroke();
        panCtx.fillStyle = t === 'S9' ? '#d8a55f' : '#9aa0a8';
        panCtx.fillText(t, sx + 6, yy);
      }
      panCtx.textBaseline = 'alphabetic'; panCtx.textAlign = 'left';
      // Danach wie in SpectrumWidget::paintEvent: Bandplan, Peak usw.
      // liegen UEBER dem Streifen.
      bandplanLeiste(W, H);
      peakAnzeige(W, H, spitze);
      lupeZeichnen(W, H, lupeNachfuehren(quelle));
      frequenzSkala(WV, H, SKALA);
      if (wfRing) { liveKnopfZeichnen(WV, H); }
    };
    panCtx.textBaseline = 'alphabetic';
    panCtx.textAlign = 'left';
  } else {
    for (let i = 0; i <= 3; i++) {
      const db = Math.round(hi - (hi - lo) * i / 3);
      panCtx.fillText(String(db), 3, 10 + i * (H - 14) / 3);
    }
  }

  // ── Spots ───────────────────────────────────────────────────────────────
  //
  // Messing, weil ein Spot eine MELDUNG ist und keine Messung des eigenen
  // Empfaengers -- aber gedaempft, damit er die Kurve nicht uebertoent. Alte
  // Spots werden blasser (spots.js: deckung); sie verschwinden nicht, das
  // entscheidet Longpath anhand der Lebenszeit.
  //
  // Die Marken werden HIER gerechnet und in `spotMarken` abgelegt, weil der
  // Fingerzeiger dieselben Stellen braucht. Zweimal rechnen hiesse: zwei
  // Rechnungen, die auseinanderlaufen koennen, und dann trifft der Finger
  // etwas anderes, als das Auge sieht.
  {
    const mitteSpot = bildMitteHz() || 0;
    spotGruppen = [];
    spotMarken = mitteSpot
      ? marken(spotsSichtbar(), mitteSpot, bildSpanneHz(192000), W)
      : [];
    if (spotMarken.length) {
      panCtx.font = '9px Menlo,ui-monospace,monospace';
      panCtx.textAlign = 'center';
      // ── Wohin die Beschriftung darf ──────────────────────────────────
      //
      // Am Telefonformat gemessen (2026-10-05): der Panadapter ist 96 px
      // hoch, und der Schrittregler deckt davon oben rechts 118 x 34 ab.
      // Er ist ein HTML-Element UEBER dem Canvas -- das Zeichnen merkt
      // nichts davon, die Marke ist einfach weg. Unten ist auch nichts
      // gewonnen: dort laeuft die Kurve.
      //
      // Also oben, und unter dem Regler ausweichen. Das Rechteck wird
      // GELESEN statt angenommen: eine Zahl, die hier steht und sich dort
      // aendert, ist genau die Art Fehler, die niemandem auffaellt.
      const rPan = pan.getBoundingClientRect();
      let sperrVonX = Infinity, sperrBisY = 0;
      if (rPan.width) {
        const el = document.querySelector('.feinschritt');
        const rr = el ? el.getBoundingClientRect() : null;
        if (rr && rr.width) {
          const k = panBreite / rPan.width;
          sperrVonX = (rr.left - rPan.left) * k;
          sperrBisY = (rr.bottom - rPan.top) * k;
        }
      }
      // Wie hoch die Schrift ueber ihrer Grundlinie steht -- GEMESSEN, nicht
      // geschaetzt. `fillText` zeichnet NACH OBEN von der Grundlinie weg;
      // wer die Grundlinie auf 4 setzt, schiebt den halben Buchstaben aus
      // dem Bild. Genau das ist am 2026-10-05 am Telefon passiert: "die
      // Spots stehen sehr weit oben, so kann man diese nicht komplett
      // sehen". Im Werkzeugbrowser fiel es nicht auf, weil dort mehr Platz
      // ueber dem Panadapter ist.
      const mass = panCtx.measureText('OE5SOS');
      const hoch = Math.ceil(mass.actualBoundingBoxAscent || 7);
      const ersteZeile = hoch + 2;         // zwei Punkte Luft zum Rand
      if (istNb()) {
        spotsWieAmMac(W, H);
      } else for (const m of spotMarken) {
        // Die hervorgehobene Station zeichnet der Block danach, oben auf.
        if (ft8MarkiertIst(m.ruf)) { continue; }
        if (m.uebrig) { continue; }   // kommt ins "+N" darunter
        const unterDemRegler = (m.x + 27) > sperrVonX;
        const oben = unterDemRegler ? sperrBisY + ersteZeile : ersteZeile;
        const y = oben + m.reihe * 11;       // Schriftgrundlinie
        panCtx.globalAlpha = m.deckung;
        panCtx.strokeStyle = '#c2924f';
        panCtx.lineWidth = 1;
        panCtx.beginPath();
        panCtx.moveTo(m.x + .5, y + 2);
        panCtx.lineTo(m.x + .5, H);
        panCtx.stroke();
        // Der Schriftzug bekommt einen dunklen Grund, sonst verschwindet er
        // ueber einem hellen Traeger.
        const b = panCtx.measureText(m.ruf).width + 6;
        // Den Kasten festhalten, in DENSELBEN Einheiten, in denen gezeichnet
        // wird. Der Finger prueft spaeter dagegen -- eine zweite Rechnung
        // waere eine zweite Wahrheit.
        m.kasten = { x: m.x - b / 2, y: y - hoch - 1, b, h: hoch + 3 };
        panCtx.globalAlpha = m.deckung * .72;
        panCtx.fillStyle = '#0b0d10';
        // Der dunkle Grund folgt derselben Messung statt einer festen 8.
        panCtx.fillRect(m.x - b / 2, y - hoch - 1, b, hoch + 3);
        panCtx.globalAlpha = m.deckung;
        panCtx.fillStyle = '#d8a55f';
        panCtx.fillText(m.ruf, m.x, y);
      }
      panCtx.globalAlpha = 1;
      // "+N" am Handy wie am Mac: was in drei Reihen keinen Platz fand, wird
      // je 40 px gesammelt und als Abzeichen in die letzte Reihe gesetzt,
      // rechts neben die Schrift, die dort schon steht. Antippen klappt die
      // Liste auf (dieselbe spotGruppen-Abfrage wie am Notebook).
      if (!istNb()) {
        const ueber = new Map();
        for (const m of spotMarken) {
          if (!m.uebrig || ft8MarkiertIst(m.ruf)) { continue; }
          const fach = Math.floor(m.x / 40);
          if (!ueber.has(fach)) { ueber.set(fach, []); }
          ueber.get(fach).push(m);
        }
        const belegt = spotMarken.filter((m) => m.kasten && !m.uebrig).map((m) => m.kasten);
        for (const liste of ueber.values()) {
          const x = liste.reduce((s, m) => s + m.x, 0) / liste.length;
          const t = `+${liste.length}`;
          const unterDemRegler = (x + 27) > sperrVonX;
          const y = (unterDemRegler ? sperrBisY + ersteZeile : ersteZeile) + 2 * 11;
          const r = { x: 0, y: y - hoch - 1, b: panCtx.measureText(t).width + 8, h: hoch + 3 };
          r.x = Math.max(0, Math.min(W - r.b, x - r.b / 2));
          const schneidet = (q) => r.x < q.x + q.b && q.x < r.x + r.b && r.y < q.y + q.h && q.y < r.y + r.h;
          for (let q = belegt.find(schneidet); q; q = belegt.find(schneidet)) { r.x = q.x + q.b + 3; }
          if (r.x + r.b > W) { continue; }
          belegt.push(r);
          spotGruppen.push({ kasten: r, spots: liste });
          panCtx.fillStyle = 'rgba(48,80,112,0.78)';
          panCtx.beginPath(); panCtx.roundRect(r.x, r.y, r.b, r.h, 3); panCtx.fill();
          panCtx.fillStyle = '#d8a55f';
          panCtx.fillText(t, r.x + r.b / 2, y);
        }
      }
      panCtx.textAlign = 'left';
    }
    // ── Aus der FT8-Liste angetippt (2026-11-26) ───────────────────────
    // Im Gedraenge um die Dial-Frequenz bekommt nicht jede Station eine
    // Beschriftung (marken: hoechstens drei Reihen). Die angetippte muss man
    // aber finden -- also eigene Marke, erste Reihe, ueber allen anderen.
    const gesucht = ft8Markiert && performance.now() < ft8Markiert.bis
      ? alleSpots().find((z) => z.ruf === ft8Markiert.ruf) : null;
    const spanneH = bildSpanneHz(192000);
    if (gesucht && mitteSpot && spanneH > 0) {
      const anteil = (gesucht.hz - mitteSpot) / spanneH + 0.5;
      if (anteil >= 0 && anteil <= 1) {
        const x = anteil * W;
        panCtx.font = '600 10px Menlo,ui-monospace,monospace';
        panCtx.textAlign = 'center';
        const hoch = Math.ceil(panCtx.measureText('OE5SOS').actualBoundingBoxAscent || 7);
        const y = hoch + 3;
        const b = panCtx.measureText(gesucht.ruf).width + 8;
        const lx = Math.max(b / 2, Math.min(W - b / 2, x));
        panCtx.globalAlpha = 1;
        panCtx.strokeStyle = '#f0a82c';
        panCtx.lineWidth = 2;
        panCtx.beginPath();
        panCtx.moveTo(x, y + 2);
        panCtx.lineTo(x, H);
        panCtx.stroke();
        panCtx.fillStyle = '#f0a82c';
        panCtx.fillRect(lx - b / 2, y - hoch - 2, b, hoch + 5);
        panCtx.fillStyle = '#1a1205';
        panCtx.fillText(gesucht.ruf, lx, y);
        panCtx.textAlign = 'left';
      }
    }
  }

  if (dbmStreifen) { dbmStreifen(); dbmStreifen = null; }

  // Raumbild: dieselben Zeilen, nur anders gezeigt. Die Spanne ist die
  // des Wasserfalls, damit beide Ansichten dasselbe Band zeigen.
  if (raumZeigen && raumbild) {
    const [rLo, rHi] = wfSpanne();
    while (neueZeilen > 0) {
      neueZeilen--;
      raumbild.zeileAufnehmen(spitze.subarray ? spitze.subarray(0, W) : spitze);
    }
    raumbild.malen(raumCtx, raumFl.width, raumFl.height, {
      bodenDbm: rLo,
      spanneDb: rHi - rLo,
      zKurve: 0.7,
      palette: (db) => rampe((db - rLo) / (rHi - rLo)),
      grund: rampe(0),
    });
    wfZeigen();
    return;
  }

  // Wasserfall: je eingetroffenem Spektrum eine Zeile — nicht je Bild.
  // Der Zwischenpuffer ist noetig, weil ein Canvas, der sich selbst als Quelle
  // zeichnet, nicht verlaesslich schiebt.
  while (neueZeilen > 0) {
    neueZeilen--;
    // WF Rate (⚙): am Notebook nur jedes n-te Spektrum als Zeile.
    if (nb && anzeigeOpt.rate > 1 && (++wfTeilZaehler % anzeigeOpt.rate) !== 0) { continue; }
    wfPuffCtx.clearRect(0, 0, wf.width, wf.height);
    wfPuffCtx.drawImage(wf, 0, 0);
    wfCtx.clearRect(0, 0, wf.width, wf.height);
    wfCtx.drawImage(wfPuff, 0, 1);
    // Der Wasserfall bekommt eine EIGENE, engere Spanne. Sobald der Server
    // echte dBm liefert, reicht die Panadapter-Spanne über 85 dB — ein
    // Träger 30 dB über dem Rauschen läge dann im dunklen Drittel der Rampe
    // und wäre kaum zu sehen. Am Pult haben Panadapter und Wasserfall aus
    // demselben Grund getrennte Regler; hier nehmen wir den Rauschboden plus
    // 55 dB, was in der Praxis vom Grundrauschen bis zum lauten Träger reicht.
    const roh = (state.hatSpektrumstrom && specWf.length === quelle.length) ? specWf : quelle;
    if (nb && state.hatSpektrumstrom) { wfPixBodenNachfuehren(roh); }
    const [wfLo, wfHi] = wfSpanne();
    const d = zeile.data;
    // Die Zeile aus den Rohpunkten, wenn sie genau passen -- nicht aus der
    // auf CSS-Breite verdichteten Kurve; sonst bliebe sie bei ~760 Spalten.
    // Vom Server: die in dB gemittelte Zeile (LogRecursive 1 s wie am Mac).
    const src = roh.length === wf.width ? roh : spitze, SW = src.length;
    for (let x = 0; x < wf.width; x++) {
      const db = src[Math.min(SW - 1, Math.floor((x + 0.5) * SW / wf.width))];
      const c = rampe((db - wfLo) / (wfHi - wfLo));
      const o = x * 4;
      d[o] = c[0]; d[o+1] = c[1]; d[o+2] = c[2]; d[o+3] = 255;
    }
    wfCtx.putImageData(zeile, 0, 0);
    ringZeile(zeile);
    wfZeileGezaehlt();
    // Die allererste Zeile fuellt den ganzen Puffer: statt einer leeren
    // dunkelblauen Flaeche, die erst nach gut einer Minute von oben her
    // Farbe bekommt, steht von Anfang an der Rauschboden da (die Rampe).
    if (wfLeer) {
      wfLeer = false;
      if (nb) {
        // Notebook wie Longpath (2026-11-30): leer (schwarz) anfangen. Die
        // erste Zeile ueber den ganzen Puffer zu strecken ergab an der Flex
        // (12 Bilder/s) eine Minute lang senkrechte Streifen, die aussahen
        // wie Signale.
        wfCtx.fillStyle = '#000'; wfCtx.fillRect(0, 1, wf.width, wf.height - 1);
      } else {
        wfCtx.drawImage(wf, 0, 0, wf.width, 1, 0, 1, wf.width, wf.height - 1);
      }
    }
    wfDreck = true;
  }
  // Nur auf die Anzeige bringen, wenn sich der Puffer wirklich geaendert hat
  // (neue Zeile, Schub, Schnitt) -- nicht bei jedem Bild.
  if (wfDreck) { wfDreck = false; wfZeigen(); }
}

// Groesse der Zeichenflaechen bei Aenderung nachfuehren (Drehen, Fenstergroesse,
// Zoomstufe, anderer Bildschirm mit anderem devicePixelRatio).
{
  anzeigeAnpassen();
  if (typeof ResizeObserver !== 'undefined') {
    new ResizeObserver(() => anzeigeAnpassen()).observe($('scope'));
  }
  window.addEventListener('resize', anzeigeAnpassen);
  try {
    window.matchMedia('(resolution: ' + (window.devicePixelRatio || 1) + 'dppx)')
      .addEventListener('change', anzeigeAnpassen);
  } catch (e) { /* aeltere Browser */ }
}

// Der AF-Regler des Telefons — mit VERSTAERKUNGSVORRAT.
//
// Bis 2026-09-30 war er `afPct/100`, also 0 bis 1,0: ein reiner Daempfer
// ohne jede Reserve. Das ist fuer eine Fernbedienung der falsche Bereich,
// denn der Ton kommt schon dem AF-Regler AM RECHNER unterworfen an — der
// TCI-Abgriff sitzt hinter WDSPs panel.gain1 (RXA.c:698). Steht der Regler
// am Mac leise, weil der Bediener dort gerade nicht zuhoert, kommt das
// Telefon leise an und konnte nichts dagegen tun.
//
// Jetzt: 70 % bleibt Faktor 1,0 (die gewohnte Stellung klingt wie bisher),
// darunter wird gedaempft, darueber bis Faktor 4 (+12 dB) verstaerkt. Der
// Bereich oberhalb ist bewusst gespreizt, damit das letzte Stueck Weg nicht
// in einem Sprung liegt.
function afFaktor(pct) {
  if (pct <= 70) { return pct / 70; }                 // 0 … 1,0
  return 1 + (pct - 70) / 30 * 3;                     // 1,0 … 4,0
}

// ── Ton ─────────────────────────────────────────────────────────────────────
// iOS gibt Ton erst nach einer Beruehrung frei. Wir versuchen es bei jeder
// Beruehrung erneut, bis es klappt — ohne einen eigenen Knopf dafuer.
// ── Den Stummschalter aushebeln (2026-10-01) ────────────────────────────────
//
// iOS stuft Ton aus einer Webseite als "Ambient" ein, und diese Kategorie
// gehorcht dem kleinen Schieber an der Seite des Telefons: steht er auf
// stumm, bleibt der eingebaute Lautsprecher still — WEB-AUDIO EINGESCHLOSSEN.
// Kopfhoerer sind davon nicht betroffen, iOS gibt dort trotzdem aus.
//
// Genau dieses Bild am 2026-10-01: alle Zahlen richtig (Rahmen kamen an, der
// Puffer war voll, der Tonknoten lief, der Regler stand auf 1,0), nichts zu
// hoeren — aber "mit ohrstöpsel geht es". Von aussen sieht das aus wie ein
// Fehler im Programm und ist keiner.
//
// Spielt die Seite ein <audio>-Element ab, wechselt iOS in die Kategorie
// "Playback", und die ignoriert den Schieber. Das Element traegt eine
// Sekunde Stille und laeuft in Schleife; es ist nicht zu hoeren und kostet
// nichts.
//
// Der Aufruf muss aus einer Beruehrung kommen — deshalb steht er in
// tonStarten() und nicht irgendwo beim Laden.
/** Sagt iOS, dass hier WIEDERGABE stattfindet — nicht Beiwerk.
 *
 *  Ohne diese Ansage legt Safari den Ton in die Kategorie "ambient", und die
 *  gehorcht dem Stummschalter am Geraet: ueber Kopfhoerer hoert man alles,
 *  ueber den Lautsprecher nichts. Genau das war am 2026-10-03 der Fall, und
 *  es war von aussen nicht zu erkennen — die Seite meldete eine tadellose
 *  Kette:
 *
 *      ctx=running  vorrat=3410  ziel=1440  takte=216
 *      af=1  vorDeckel=-33  nachDeckel=-32
 *
 *  Also voller Pegel direkt vor dem Ausgang. Der Ton verliess die Seite und
 *  wurde erst vom Betriebssystem verworfen.
 *
 *  navigator.audioSession gibt es seit iOS 16.4. Wo es fehlt, bleibt der
 *  alte Behelf darunter.
 */
function wiedergabeSitzungSetzen() {
  try {
    if (navigator.audioSession) {
      navigator.audioSession.type = 'playback';
      return true;
    }
  } catch (e) { /* dann eben der Behelf */ }
  return false;
}

/** Der alte Behelf fuer iOS vor 16.4: eine Sekunde Stille in Schleife.
 *
 *  Hier stand `el.volume = 0`, und das war der Fehler — ein Element mit
 *  Lautstaerke null gilt Safari nicht als Wiedergabe und verschiebt die
 *  Kategorie darum NICHT. Die Datei ist ohnehin Stille; die Lautstaerke muss
 *  nicht zusaetzlich auf null stehen, damit nichts zu hoeren ist. Der
 *  Kommentar daneben hat es die ganze Zeit zugegeben ("ohne geht es eben nur
 *  mit Hoerer") — nur las es niemand als Fehlerbeschreibung.
 */
function stummesElementStarten() {
  const el = $('stillhalter');
  if (!el) { return; }
  try {
    const p = el.play();
    if (p && p.catch) { p.catch(() => { /* dann bleibt es beim Hoerer */ }); }
  } catch (e) { /* desgleichen */ }
}

async function tonStarten() {
  // Riegel gegen Doppelstart. `state.node` allein reicht NICHT: zwischen der
  // Pruefung und dem Setzen liegen zwei await-Stellen, und ein einziger Tipp
  // loest ueber 'touchend' UND 'click' zwei Laeufe aus. Ergebnis waren
  // zuverlaessig zwei AudioContexts, von denen der erste nie wieder
  // geschlossen wurde (Durchsicht 2026-09-30).
  if (state.node || state.tonStartLaeuft) { return; }
  state.tonStartLaeuft = true;
  try {
    // ZUERST: iOS in die Playback-Kategorie bringen, BEVOR der AudioContext
    // entsteht. Danach gehorcht der Ton dem Stummschalter nicht mehr.
    // Erst die richtige Schnittstelle, dann der Behelf — beide schaden
    // einander nicht.
    state.sitzungGesetzt = wiedergabeSitzungSetzen();
    stummesElementStarten();

    const AC = window.AudioContext || window.webkitAudioContext;
    if (!AC) { throw new Error('Dieser Browser kennt keinen AudioContext'); }
    // KEINE Abtastrate vorgeben. Die Rate ist eine Eigenschaft des
    // Ausgabegeraets, nicht unsere Wahl: iOS liefert je nach Hoerer 48000,
    // 44100 oder bei Bluetooth auch 16000, und eine abweichende Vorgabe
    // wird dort teils ignoriert, teils schlaegt die Erzeugung fehl. Wir
    // brauchen sie ohnehin nicht — TonKern rechnet auf ctx.sampleRate um,
    // was immer das ist.
    const ctx = new AC({ latencyHint: 'interactive' });

    // SOFORT aufwecken, noch im Fingertipp — nicht erst am Ende.
    //
    // Weiter unten steht `await ctx.resume()`, und dorthin fuehren zwei
    // `await ctx.audioWorklet.addModule(...)`. iOS raeumt die Berechtigung
    // eines Fingertipps aber mit dem ERSTEN await ab: was danach kommt, gilt
    // nicht mehr als vom Bediener ausgeloest, und `resume()` wird stillschweigend
    // nicht ausgefuehrt. Der Kontext bleibt `suspended`, die Tondaten laufen
    // in den Ring, der Vorrat steht am Anschlag — und zu hoeren ist nichts.
    // Genau das meldete die Seite am 2026-10-02: `ctx=suspended`,
    // `rahmen=11490`, `vorrat=12000`. Betreiber: "ton geht nicht".
    //
    // Hier ist die Berechtigung noch da. Das Ergebnis wird nicht abgewartet
    // (ein await waere genau der Fehler, den diese Zeile vermeidet); das
    // `await ctx.resume()` unten bleibt als zweiter Versuch stehen.
    try { ctx.resume(); } catch (e) { /* zweiter Versuch kommt unten */ }

    const gain = ctx.createGain();
    gain.gain.value = afFaktor(state.afPct);

    let node = null;
    let weg = null;

    if (ctx.audioWorklet) {
      // Der gute Weg: eigener Audio-Faden, stottert nicht, wenn der
      // Hauptfaden den Wasserfall zeichnet.
      await ctx.audioWorklet.addModule('ton-kern.js');   // muss zuerst
      await ctx.audioWorklet.addModule('rx-worklet.js');
      node = new AudioWorkletNode(ctx, 'rx-worklet', {
        outputChannelCount: [2],
        // srcRate ist die ausgehandelte Rate, nicht die des Ausgangs — ohne
        // sie liefe der Ton bei 12 kHz Quelle viermal zu schnell.
        processorOptions: { srcRate: state.audioRate },
      });
      // Leerlauf zaehlen statt wegwerfen. Das Worklet meldet bei jedem 32.
      // leeren Block; ohne diese Zeile war die einzige Diagnose fuer
      // stotternden Ton ein leerer Rumpf, und der Leerlauf musste von Hand
      // ueber den Scheitelfaktor ausgeschlossen werden.
      node.port.onmessage = (e) => {
        if (e.data && e.data.type === 'starved') {
          state.tonLeerlauf = (state.tonLeerlauf || 0) + 32;
          state.tonLeerlaufZuletzt = performance.now();
        }
      };
      weg = 'worklet';
      state.tonImHauptfaden = false;
    } else {
      // ── Rueckfall: ScriptProcessorNode ───────────────────────────────────
      //
      // `AudioWorklet` ist [SecureContext]. Eine Seite, die ueber http von
      // einer LAN-Adresse kommt — also genau der Fall "Telefon im eigenen
      // Netz" —, ist KEIN sicherer Kontext, und dann ist ctx.audioWorklet
      // schlicht undefined. Am 2026-09-30 an http://172.30.30.121:8767
      // gemessen: isSecureContext false, audioWorklet undefined,
      // createScriptProcessor vorhanden.
      //
      // Der ScriptProcessorNode ist veraltet und laeuft im Hauptfaden, kann
      // also unter Last knacken. Fuer 12 kHz Sprache reicht er, und stumm
      // ist erheblich schlimmer als gelegentlich rauh. Sobald die Seite
      // ueber https ausgeliefert wird, greift von selbst wieder der obere
      // Zweig.
      const kern = new TonKern({ ausgabeRate: ctx.sampleRate, srcRate: state.audioRate });
      // 2048 Proben sind bei 48 kHz rund 43 ms — gross genug, dass der
      // Hauptfaden dazwischen zeichnen darf, klein genug, dass die
      // Verzoegerung nicht auffaellt.
      //
      // EIN Eingangskanal, nicht null. Ein ScriptProcessorNode ohne Eingang
      // wird nicht überall getaktet: manche Umsetzungen rufen
      // onaudioprocess nur, wenn etwas hineinfliesst, und Safari gehoert
      // dazu. Der Knoten haengt dann stumm im Graphen, und niemand sieht,
      // warum. Deshalb bekommt er unten eine stille Quelle vorgeschaltet —
      // sie liefert Nullen und dient nur dem Takt.
      state.tonImHauptfaden = true;
      const sp = ctx.createScriptProcessor(2048, 1, 2);
      let leerZaehler = 0;
      sp.onaudioprocess = (ev) => {
        state.tonTakte = (state.tonTakte || 0) + 1;
        const out = ev.outputBuffer;
        const voll = kern.zieh(out.getChannelData(0), out.getChannelData(1), out.length);
        // Fuellstand nach draussen melden: die Bildschleife laeuft auf
        // DEMSELBEN Faden wie dieser Rueckruf und muss ihm ausweichen
        // koennen, bevor es knackt. Zwei Zuweisungen je Block.
        state.tonVorrat = kern.have;
        state.tonZiel = kern.target;
        // Denselben Leerlauf melden wie das Worklet, damit die Fusszeile auf
        // beiden Wegen dasselbe sagt.
        if (!voll && !kern.muted && (++leerZaehler & 31) === 0) {
          state.tonLeerlauf = (state.tonLeerlauf || 0) + 32;
          state.tonLeerlaufZuletzt = performance.now();
        }
      };
      // Die stille Quelle, die den Takt garantiert (siehe oben). Ein
      // ConstantSourceNode mit offset 0 liefert Nullen, kostet nichts und
      // haelt den ScriptProcessor am Laufen.
      let takt = null;
      try {
        takt = ctx.createConstantSource();
        takt.offset.value = 0;
        takt.connect(sp);
        takt.start();
      } catch (e) {
        // Kennt der Browser ConstantSourceNode nicht, tut es auch ein
        // leerer Puffer in Dauerschleife.
        try {
          const leer = ctx.createBuffer(1, ctx.sampleRate, ctx.sampleRate);
          const q = ctx.createBufferSource();
          q.buffer = leer; q.loop = true; q.connect(sp); q.start();
          takt = q;
        } catch (e2) { /* dann eben ohne — auf Chrome laeuft es auch so */ }
      }

      // Eine Huelle, die sich nach aussen wie der Worklet-Knoten verhaelt —
      // so kennt der Rest der Seite nur EINEN Weg.
      node = {
        _sp: sp, _kern: kern,
        connect: (z) => sp.connect(z),
        disconnect: () => { try { if (takt) takt.disconnect(); } catch (e) {} sp.disconnect(); },
        port: { postMessage: (m) => {
          if (m.type === 'pcm') { kern.push(m.data, m.channels); }
          else if (m.type === 'mute') { kern.muted = !!m.value; }
          else if (m.type === 'flush') { kern.leeren(); }
          else if (m.type === 'rate') { kern.setRate(m.value); }
        } },
      };
      weg = 'scriptprocessor';
    }

    // ── Begrenzer, damit der Verstärkungsvorrat nicht klirrt ──────────────
    //
    // Seit der AF-Regler bis Faktor 4 verstärkt, kann ein starkes Signal die
    // Vollaussteuerung überschreiten — die AGC des Empfängers liefert in der
    // Regelung Spitzen um 0,98, mal 4 sind das 3,9. Digitales Klirren klingt
    // scheußlich und wird für einen Fehler des Programms gehalten.
    //
    // Der Begrenzer greift erst bei -3 dBFS, arbeitet mit Verhältnis 20:1 und
    // ohne Kniebereich: unterhalb tut er nichts, oberhalb hält er. Das ist
    // kein Klangeingriff, sondern ein Deckel — Kompression im eigentlichen
    // Sinn (Dynamik verdichten) wäre eine Gestaltungsfrage und steht hier
    // ausdrücklich nicht.
    const deckel = ctx.createDynamicsCompressor();
    // Schwelle dicht unter Vollaussteuerung, nicht bei -3 dBFS.
    //
    // Bei -3 griff er auch in der Stellung 70 %, die ausdruecklich als
    // "klingt wie bisher" zugesagt ist: die AGC des Empfaengers liefert in
    // der Regelung Spitzen um 0,98 (-0,2 dBFS), und die liegen ueber -3.
    // Der Deckel zog damit jede Sprachspitze 20:1 zusammen — aus einem
    // Schutz gegen Klirren war unversehens ein Klangeingriff geworden.
    // Gefunden bei der Durchsicht der eigenen Reparatur (2026-09-30).
    //
    // Bei -1 dBFS bleibt die Eins-zu-eins-Stellung unangetastet (dort kann
    // nichts ueber 1,0 kommen, die Quelle ist ja begrenzt) und der Deckel
    // tut genau das, wofuer er da ist: er faengt ab, was der
    // Verstaerkungsvorrat darueber hinaustreibt.
    deckel.threshold.value = -1;
    deckel.knee.value = 0;
    deckel.ratio.value = 20;
    deckel.attack.value = 0.003;
    deckel.release.value = 0.25;

    node.connect(gain);
    gain.connect(deckel);
    deckel.connect(ctx.destination);

    // Zwei Horchposten, damit sich nachweisen laesst, WO ein Ton verschwindet:
    // einer am Regler (vor dem Begrenzer), einer am Ausgang. Die Seite misst
    // sich damit selbst und meldet es — auf einem Telefon ist das der einzige
    // Weg, an diese Zahlen zu kommen.
    try {
      state.mess1 = ctx.createAnalyser(); state.mess1.fftSize = 2048;
      state.mess1.smoothingTimeConstant = 0;
      gain.connect(state.mess1);
      state.mess2 = ctx.createAnalyser(); state.mess2.fftSize = 2048;
      state.mess2.smoothingTimeConstant = 0;
      deckel.connect(state.mess2);
    } catch (e) { /* ohne Messpunkte laeuft es trotzdem */ }
    await ctx.resume();

    state.audio = ctx; state.node = node; state.gain = gain;
    state.tonWeg = weg; state.tonFehler = null;
    // Fuer die Fehlersuche erreichbar (siehe window.__link oben).
    window.__audioCtx = ctx; window.__gain = gain; window.__node = node;
  } catch (e) {
    // Kein Ton ist kein Grund, die Bedienung zu verlieren — aber er darf
    // auch nicht STILL fehlen. Genau das war der Fall: ein console.warn, und
    // die Seite tat weiter, als liefe alles. Die gemessenen Datenraten haben
    // dann ankommende Bytes belegt, nicht hoerbaren Ton.
    state.tonFehler = (window.isSecureContext === false)
      ? 'kein Ton — die Seite laeuft ohne sicheren Kontext'
      : ('kein Ton — ' + (e && e.message ? e.message : e));
    console.warn('Ton nicht verfuegbar:', e);
  } finally {
    state.tonStartLaeuft = false;
  }
}
// Der sichtbare Weg: ein Knopf, der sagt, was er tut -- und der EINZIGE
// (Runde 116, 2026-12-08, Martin: ohne TON EIN nie Ton). Bis dahin startete
// jede Beruehrung irgendwo auf der Seite den Ton mit; am Notebook spielte so
// der FT8-Ton, nachdem nur ein Moduskopf angeklickt war.
$('tonAn').addEventListener('click', async () => {
  // Steht ein alter Kontext still (iOS: 'interrupted' nach Anruf oder
  // fremder Ton-App, oder 'suspended' nach langem Schlaf), weckt ihn ein
  // resume() oft nicht mehr -- und tonStarten() stieg wegen state.node
  // sofort aus: der Knopf blieb "TON EIN", egal wie oft man tippte
  // (Martin 2026-12-01: "ton liess sich am handy nicht einschalten").
  // Darum: alten Kontext weg und im SELBEN Tippen neu aufbauen. Das muss
  // vor jedem await geschehen, sonst ist die Berechtigung des Tippens weg.
  if (state.audio && state.audio.state !== 'running') {
    const alt = state.audio;
    try { alt.close(); } catch (e) { /* ohnehin tot */ }
    state.audio = null; state.node = null; state.gain = null;
    state.tonStartLaeuft = false;
  }
  await tonStarten();
  zeichneTonKnopf();
  // Nach dem Tippen melden: das ist der Augenblick, in dem sich
  // entscheidet, ob die Tonkette steht. Ohne diese Zeile muss man raten,
  // ob der Knopf gedrueckt wurde und was er bewirkt hat.
  setTimeout(() => melde('knopf'), 1500);
});
['touchend', 'click'].forEach(ev =>
  document.addEventListener(ev, async () => {
    // Fangnetz: steht ein fertiger Kontext still, hilft kein neuer Aufbau —
    // `tonStarten` steigt bei vorhandenem `state.node` sofort wieder aus.
    // Ein stiller Kontext braucht genau eines: ein `resume()` im Fingertipp.
    // Darum SYNCHRON und vor jedem await, sonst ist die Berechtigung weg.
    // Nur ein Kontext, den TON EIN schon gebaut hat, wird hier geweckt --
    // gestartet wird nie (Runde 116).
    if (state.audio && state.audio.state !== 'running') {
      try { state.audio.resume(); } catch (e) { /* beim naechsten Tipp wieder */ }
    }
    zeichneTonKnopf();
  }, { passive: true }));

// Testton: ein Sinus durch DIESELBE Kette (Regler, Begrenzer, Ausgang).
// Hoert man ihn nicht, liegt es an der Kette oder am Geraet — hoert man ihn,
// liegt es an den Daten. Das trennt die beiden Faelle in einem Griff.
// Erreichbar ueber langes Tippen auf die Datenrate oben rechts.
async function testton() {
  await tonStarten();
  const C = state.audio;
  if (!C) { return; }
  try {
    const o = C.createOscillator();
    o.frequency.value = 700;
    const g = C.createGain();
    g.gain.value = 0.25;
    o.connect(g);
    // Bewusst am Regler VORBEI direkt an den Ausgang: so prueft der Ton die
    // Ausgabe des Geraets, nicht unsere Lautstaerkerechnung.
    g.connect(C.destination);
    o.start();
    setTimeout(() => { try { o.stop(); o.disconnect(); g.disconnect(); } catch (e) {} }, 2000);
    melde('testton');
  } catch (e) { /* nichts */ }
}
(() => {
  const r = $('rate');
  if (!r) { return; }
  let halt = null;
  const an = () => { halt = setTimeout(testton, 700); };
  const aus = () => { clearTimeout(halt); };
  ['touchstart', 'mousedown'].forEach(e => r.addEventListener(e, an, { passive: true }));
  ['touchend', 'touchcancel', 'mouseup', 'mouseleave'].forEach(e =>
    r.addEventListener(e, aus, { passive: true }));
})();

// Der Knopf steht da, solange kein Ton laeuft, und verschwindet danach.
function zeichneTonKnopf() {
  const k = $('tonAn');
  if (!k) { return; }
  const laeuft = !!state.node && state.audio && state.audio.state === 'running';
  k.hidden = laeuft;
  if (!laeuft) { k.textContent = state.tonFehler ? 'TON?' : 'TON EIN'; }
}
setInterval(zeichneTonKnopf, 1000);
zeichneTonKnopf();

link.addEventListener('audio', (e) => {
  // FT8 in der App (ft8-lokal.js): VOR der Weitergabe an das Worklet, denn
  // die gibt den Puffer ab.
  if (e.detail.receiver === state.trx || e.detail.receiver === undefined) {
    const r = e.detail.rate >= 8000 && e.detail.rate <= 96000 ? e.detail.rate : state.audioRate;
    ft8Lokal.ton12k(e.detail.vals, r, e.detail.channels || 1);
    ft8WfSpeisen(e.detail.vals, r, e.detail.channels || 1);
  }
  if (!state.node) return;
  // Kanalzahl aus dem Rahmen ableiten, nicht raten: wir bitten um mono, aber
  // ein Server darf stereo schicken.
  const kanaele = e.detail.channels || 1;
  state.node.port.postMessage(
    { type: 'pcm', data: e.detail.vals, channels: kanaele }, [e.detail.vals.buffer]);
});

// ── Regler ──────────────────────────────────────────────────────────────────
function reglerBinden(trackId, beiWert) {
  const track = $(trackId);
  const setzen = (ev) => {
    const r = track.getBoundingClientRect();
    const x = (ev.touches ? ev.touches[0].clientX : ev.clientX) - r.left;
    beiWert(Math.max(0, Math.min(100, Math.round(x / r.width * 100))));
  };
  track.addEventListener('pointerdown', (e) => { track.setPointerCapture(e.pointerId); setzen(e); });
  track.addEventListener('pointermove', (e) => { if (track.hasPointerCapture(e.pointerId)) setzen(e); });
}
function afSetzen(p) {
  state.afPct = Math.max(0, Math.min(100, Math.round(p)));
  if (state.gain) state.gain.gain.value = afFaktor(state.afPct);
  zeichneBedienung();
}
reglerBinden('afTrack', afSetzen);
reglerBinden('pwrTrack', (p) => link.send(`drive:${state.trx},${p}`));

// ── Lautsprecher der Station (2026-11-30) ───────────────────────────────────
// AF oben regelt nur das Telefon. Dieser Knopf schaltet am Mac den
// Hauptausgang stumm -- derselbe Schalter wie der Lautsprecherknopf dort.
// Der Ton zur App zweigt in Longpath VOR diesem Schalter ab und laeuft
// weiter. Gezeigt wird nur, was Longpath meldet (`mute:`); bis zur ersten
// Meldung ist der Zustand unbekannt, dann bleibt der Knopf ruhig.
$('stationLs').addEventListener('click', () => {
  const stumm = link.st.stationStumm === true;
  link.send(`mute:${stumm ? 'false' : 'true'}`);
});
function stationLsZeichnen() {
  const el = $('stationLs');
  const stumm = link.st.stationStumm === true;
  if (el.classList.contains('stumm') !== stumm) {
    el.classList.toggle('stumm', stumm);
    el.setAttribute('aria-label', stumm ? 'Lautsprecher der Station wieder einschalten'
                                        : 'Lautsprecher der Station stummschalten');
  }
}
link.addEventListener('state', stationLsZeichnen);
// Beim Verbinden einmal fragen: im Anmeldeschwall steht `mute:` nicht
// verlaesslich.
link.addEventListener('ready', () => link.send('mute'));

// ── Abstimmen durch Wischen im Spektrum ─────────────────────────────────────
// Eine Wischbewegung verschiebt die Frequenz um so viele Hertz, wie sie
// Bildpunkte zuruecklegt — bezogen auf die tatsaechliche Abtastrate.
let wischMitteHz = 0;   // Bildmitte beim Aufsetzen (Runde 55)
let wischVon = null, wischHz = 0, wischAktiv = false, wischLetzt = 0, wischZiel = null;

// Ab wie vielen Bildpunkten ein Wisch als Wisch gilt. Darunter war es ein
// Tipp, und ein Tipp darf die Frequenz NICHT verstellen: ein Daumen trifft
// nie auf den Punkt genau, und bis 2026-09-30 verstimmte jede Beruehrung des
// Wasserfalls das Geraet (Durchsicht, 3/3 bestaetigt).
const kWischTotzone = 10;
// Nicht bei jedem Bewegungsereignis senden. Ein Telefon liefert 60 bis 120
// davon je Sekunde, und jedes war ein eigener vfo-Befehl ueber die Leitung —
// beim langsamen Ziehen ueber das Band waren das Hunderte in Folge.
const kWischAbstandMs = 60;

$('scope').addEventListener('pointerdown', (e) => {
  // Rechte/mittlere Maustaste stimmt nicht ab (am Mac: Kontextmenue).
  if (e.pointerType === 'mouse' && e.button !== 0) { wischVon = null; return; }
  // Runde 54: der Streifen rechts gehoert nicht zur Achse -- dort kein Abstimmen.
  const rS = $('scope').getBoundingClientRect();
  if (istNb() && e.clientX - rS.left > rS.width * achseAnteil()) { wischVon = null; return; }
  wischVon = e.clientX; wischHz = link.st.vfo[state.trx][0]; wischMitteHz = bildMitteHz() || 0;
  wischAktiv = false; wischLetzt = 0; wischZiel = null;
  $('scope').setPointerCapture(e.pointerId);
});
$('scope').addEventListener('pointermove', (e) => {
  if (wischVon === null) return;
  const weg = e.clientX - wischVon;
  if (!wischAktiv) {
    if (Math.abs(weg) < kWischTotzone) return;
    // Gesperrt: das Bild bleibt stehen, nur die Marke LOCK leuchtet auf.
    if (vfoGesperrt()) { sperreAnstossen(); wischVon = null; return; }
    wischAktiv = true;
    // Das Bild festhalten, solange der Finger unten ist.
    //
    // Longpath fuehrt die Bildmitte der Abstimmung nach
    // (RadioModel.cpp: setCenterFrequency(slice->frequency())). Das Bild
    // wandert also MIT, die Mitte bleibt die Mitte — und sichtbar aendert
    // sich nur die Zahl. Betreiber am 2026-10-01: "beim wischen nach rechts
    // und links ändert sich nur die frequenz".
    //
    // Was man beim Abstimmen sehen will, ist das Gegenteil: ein stehendes
    // Bild, durch das der Abstimmstrich faehrt, damit man sieht, WOHIN man
    // faehrt. Solange der Finger unten ist, wird deshalb kein neues Bild
    // angenommen und der Strich wandert stattdessen. Beim Loslassen laeuft
    // es normal weiter.
    state.bildHalten = true;
  }
  // Mit der GEZEIGTEN Spanne rechnen, nicht mit der vollen DDC-Breite.
  // Vorher stand hier immer iqRate (192 kHz): bei 373 Punkten waren das
  // 515 Hz je Bildpunkt, und die Frequenz sprang beim Abstimmen in
  // Halbkilohertz-Schritten. Betreiber am 2026-10-01: "frequenz kann man
  // zwar ändern, aber sehr schlecht".
  const spanne = bildSpanneHz(192000);
  const proPixel = spanne / ($('scope').getBoundingClientRect().width * achseAnteil());
  // Das Raster folgt der Spanne: wer eng zoomt, will auch fein abstimmen.
  // 10 Hz bei schmaler Sicht, 100 Hz bei breiter — sonst zappelt die
  // Anzeige, ohne dass man das Signal trifft.
  // Runde 57: am Notebook auf den Abstimmschritt wie am Mac (m_stepHz in
  // mouseReleaseEvent/mouseMoveEvent), am Telefon nach der Spanne.
  const raster = istNb() ? (kFeinHz || 100) : spanne <= 24000 ? 10 : (spanne <= 96000 ? 50 : 100);
  // PLUS, nicht minus: der Finger zieht den ZEIGER, nicht das Band.
  //
  // Solange das Bild mitwanderte, galt die Karten-Konvention — Finger nach
  // rechts schob das Band nach rechts, man fuhr also abwaerts. Seit das Bild
  // beim Abstimmen steht (bildHalten), zieht man den Zeiger durch ein
  // stehendes Spektrum, und dann muss er dem Finger folgen: rechts ist
  // rechts, und rechts sind die hoeheren Frequenzen.
  //
  // Betreiber am 2026-10-01: "zeiger geht genau seitenverkehrt". Ich hatte
  // beim Umbau die alte Richtung stehen lassen.
  const neu = Math.round((wischHz + weg * proPixel) / raster) * raster;
  wischZiel = neu;
  state.wischZielHz = neu;
  // Wie weit der Strich vom Bildmittelpunkt weg ist, in Bildpunkten.
  state.wischVersatzPx = weg;
  // Strich und Zahl folgen dem Finger SOFORT, nicht erst der naechsten
  // Meldung von Longpath (2026-11-30).
  zeichneKopf();
  const jetzt = performance.now();
  if (jetzt - wischLetzt < kWischAbstandMs) return;
  wischLetzt = jetzt;
  vfoSenden(neu);
});
// ── Filterkanten: NICHT ziehbar (2026-11-30) ─────────────────────────────────
//
// Vom 25.11. bis heute liessen sich die Kanten des Durchlasses im Bild
// ziehen. Betreiber am 2026-11-30: „durch klicken am wasserfall ändert sich
// nur die bandbreite. bandbreite soll sich bei der app nur mit den pillen
// verändern lassen." Ein SSB-Durchlass ist am Telefon schmaler als zwei
// Griffe zusammen; jeder Zug im Bild traf eine Kante statt abzustimmen.
// Die Bandbreite stellen jetzt nur noch die Filterpillen. Das ganze Bild
// gehoert dem Abstimmen.

// ── Kneifen zum Vergroessern (2026-10-01) ───────────────────────────────────
//
// Betreiber: "vergrössern kann ich leider nicht". Es gab schlicht keinen Weg.
//
// Die Spanne wird am SERVER beschnitten (spectrum_start, vierter Wert), nicht
// hier — nur so steigt die Aufloesung wirklich. Schnitte der Browser zu,
// malte er dieselben groben Punkte nur breiter.
const kSpannen = [6000, 12000, 24000, 48000, 96000, 192000];
let kneifVon = 0;        // Fingerabstand beim Beginn der Geste
let kneifSpanne = 0;     // Spanne beim Beginn der Geste
const zeiger = new Map();

function spanneSetzen(hz) {
  const neu = kSpannen.reduce((a, b) =>
    Math.abs(b - hz) < Math.abs(a - hz) ? b : a);
  if (neu === state.spanneHz) { return; }
  state.spanneHz = neu;
  link.send(`spectrum_start:${state.trx},${punkte},12,${neu}`);
  // Nach einem Zoom decken dieselben Zeilen eine andere Bandbreite ab.
  // Schieben hilft da nicht — ein Schnitt sagt, ab wo der neue Massstab
  // gilt, und laesst das Alte sichtbar hinauswandern.
  wasserfallSchnitt();
  zeichneKopf();
}

// Kneifen gibt es seit dem 2026-10-01 — aber eine Geste, die man nicht sieht,
// gibt es fuer den Bediener nicht: er hat am 2026-10-02 erneut nach dem
// Vergroessern gefragt. Zwei Tasten neben der Spannenanzeige sagen es selbst.
function spanneStufe(richtung) {
  const i = kSpannen.indexOf(state.spanneHz);
  const j = (i < 0 ? kSpannen.indexOf(48000) : i) + richtung;
  if (j < 0 || j >= kSpannen.length) { return; }
  spanneSetzen(kSpannen[j]);
}
$('zoomRein').addEventListener('click', () => spanneStufe(-1));
$('zoomRaus').addEventListener('click', () => spanneStufe(+1));

// ── Zoomleiste S B − + am Notebook (2026-12-03) ─────────────────────────────
//
// Wie am Mac (MainWindow.cpp, „Die vier Zoomknoepfe"): − und + eine Stufe,
// B das ganze Band, S der Bandplan-Abschnitt, in dem die Bildmitte liegt —
// dieselbe Quelle wie die Bandplan-Leiste (bandplan.js), 10 % Luft.
// Unterschied zum Mac: die App kann die Bildmitte nicht verschieben, ohne
// abzustimmen. Sie waehlt deshalb die kleinste Spanne, die den Abschnitt um
// die jetzige Mitte herum ganz zeigt (hoechstens 192 kHz).
function zoomAufBandplan(ganzesBand) {
  const mitteHz = link.st.dds[state.trx] ||
    (link.st.vfo[state.trx] ? link.st.vfo[state.trx][0] : 0);
  if (!mitteHz) { return; }
  const f = mitteHz / 1e6;
  let lo = 0, hi = 0;
  for (const [a, b] of BP_ABSCHNITTE) {
    if (f < a || f > b) { continue; }
    lo = a; hi = b;
    if (ganzesBand) {
      let wuchs = true;
      while (wuchs) {
        wuchs = false;
        for (const [c, d] of BP_ABSCHNITTE) {
          if (d < lo - 0.001 || c > hi + 0.001) { continue; }
          if (c < lo) { lo = c; wuchs = true; }
          if (d > hi) { hi = d; wuchs = true; }
        }
      }
    }
    break;
  }
  if (hi <= lo) { return; }
  const noetig = 2 * Math.max(f - lo, hi - f) * 1e6 * 1.1;
  const passt = kSpannen.find(sp => sp >= noetig) || kSpannen[kSpannen.length - 1];
  if (passt === state.spanneHz) { return; }
  state.spanneHz = passt;
  link.send(`spectrum_start:${state.trx},${punkte},12,${passt}`);
  wasserfallSchnitt();
  zeichneKopf();
}
$('dbmAuf').addEventListener('click', () => nbDecke(+10));
$('dbmAb').addEventListener('click', () => nbDecke(-10));
['pointerdown', 'pointerup', 'pointermove'].forEach(ev =>
  $('dbmPfeile').addEventListener(ev, (e) => e.stopPropagation()));
$('zoomS').addEventListener('click', () => zoomAufBandplan(false));
$('zoomB').addEventListener('click', () => zoomAufBandplan(true));
$('zoomM').addEventListener('click', () => spanneStufe(+1));
$('zoomP').addEventListener('click', () => spanneStufe(-1));
['pointerdown', 'pointerup', 'pointermove'].forEach(ev =>
  $('zoomLeiste').addEventListener(ev, (e) => e.stopPropagation()));

// ── Feinschritt +/- 100 Hz, rechts oben im Panadapter (2026-10-02) ─────────
//
// Betreiber: "vielleicht sollte ein plus und minus oben rechts im panadapter
// sein um die frequenz um +/- 100 zu verschieben". Wischen trifft auf ein
// paar hundert Hertz genau — fuer das letzte Stueck auf eine Station ist das
// zu grob, und das Eintippblatt ist dafuer zu umstaendlich.
// ── VFO-Sperre (2026-11-27) ─────────────────────────────────────────────────
// Wie LOCK am Mac: `lock:rx,true|false` (TciProtocol::handleLockCommand ->
// SliceModel::setLocked). Ist sie an, schickt die Seite KEIN `vfo:` mehr --
// Wischen, Tippen, Spots, Band, Eintippen, Feinschritt laufen alle ueber
// vfoSenden(). Der Zustand kommt nur vom Server (Init-Burst, Gegenmeldung).
const vfoGesperrt = () => link.st.lock[state.trx] === true;
function sperreZeigen() {
  const an = vfoGesperrt();
  $('sperrMarke').toggleAttribute('hidden', !an);
  $('sperre').classList.toggle('on', an);
  document.querySelector('.vfo').classList.toggle('gesperrt', an);
}
function sperreAnstossen() {
  // Kurz aufleuchten lassen: der Griff kam an, gedreht wird nicht.
  const m = $('sperrMarke');
  m.classList.remove('stoss'); void m.offsetWidth; m.classList.add('stoss');
}
// ── Die Bandtaste (2026-11-30) ──────────────────────────────────────
// Ein Druck geht als `band:` an Longpath und dort durch den Bandstapel wie
// die Taste am Mac: auf einem anderen Band zur letzten Stelle samt
// Betriebsart, auf demselben Band zum naechsten Eintrag. Bisher ging hier
// eine feste Bandmitte als `vfo:` hinaus, und Longpath vergass, wo man war.
//
// Ein Longpath ohne `band:` schweigt dazu. Dann nach 800 ms die alte
// Bandmitte -- und ab da gleich, bis zur naechsten Verbindung.
let bandTaste = null;            // null = unbekannt, true/false = gesehen
let bandWarten = null;
function bandDruecken(b) {
  if (vfoGesperrt()) { sperreAnstossen(); return false; }
  const mitte = () => { vfoSenden(b.mitte); wasserfallSchnitt(); letzteMitteHz = b.mitte; };
  if (bandTaste === false) { mitte(); return true; }
  link.send(`band:${state.trx},${b.n}`);
  clearTimeout(bandWarten);
  if (bandTaste === null) {
    bandWarten = setTimeout(() => { bandTaste = false; mitte(); }, 800);
  }
  return true;
}
let bandStapelUhr = null;
function bandStapelZeigen(text, warn) {
  const el = $('bandStapel');
  if (!el || !text) { return; }
  el.textContent = text;
  el.classList.toggle('warn', !!warn);
  el.classList.add('an');
  clearTimeout(bandStapelUhr);
  bandStapelUhr = setTimeout(() => el.classList.remove('an'), 2500);
}
// Jede Verbindung kann ein anderes Longpath sein.
link.addEventListener('ready', () => { bandTaste = null; });
link.addEventListener('bandok', () => { bandTaste = true; clearTimeout(bandWarten); });
link.addEventListener('bandfehler', (e) => {
  bandTaste = true; clearTimeout(bandWarten);
  const t = ((e.detail || {}).text || '').trim();
  bandStapelZeigen(t === 'gesperrt' ? 'LOCK — Band bleibt' : t, true);
});
link.addEventListener('bandstapel', (e) => {
  // Den Wasserfall schneidet mitteVerfolgen() selbst: ein Sprung ueber das
  // ganze Bild ist dort ein Schnitt.
  bandStapelZeigen(((e.detail || {}).text || '').trim(), false);
});

function vfoSenden(hz) {
  if (vfoGesperrt()) { sperreAnstossen(); return false; }
  link.send(`vfo:${state.trx},0,${hz}`);
  return true;
}
let kFeinHz = 100;          // die Schritt-Chips stellen ihn (schrittSetzen)
function feinschritt(d) {
  const v = link.st.vfo[state.trx] ? link.st.vfo[state.trx][0] : null;
  if (!v) { return; }
  vfoSenden(v + d);
  // Nicht selbst schieben — mitteVerfolgen() tut es, sobald das Geraet die
  // neue Frequenz bestaetigt. Zweimal schieben hiesse doppelt schieben.
}
$('feinAb').addEventListener('click', () => feinschritt(-kFeinHz));

// ── Mausrad und Pfeiltasten am Notebook (2026-11-30) ─────────────────────────
//
// Wie Longpath am Mac (SpectrumWidget::wheelEvent / wheelStepsFor /
// snapTuneHz): Rad ueber dem Bild = ein Abstimmschritt, auf das Raster des
// Schritts gerastet; Ctrl/Cmd+Rad = Zoom (Rad hoch = enger). Trackpad-Pixel
// werden zu Schritten je 15 px gesammelt, hoechstens ein Schritt je 50 ms,
// seitliches Wischen zaehlt nicht. LOCK sperrt beides (vfoSenden).
function rastSchritt(hz, schritt, n) {
  // snapTuneHz: erst aufs Raster, ein angebrochener Schritt nach unten zaehlt.
  if (schritt <= 0) { return hz; }
  const f = Math.round(hz);
  let t = Math.trunc(f / schritt);
  if (n < 0 && f % schritt !== 0) { n++; }
  return (t + n) * schritt;
}
function rastAbstimmen(n) {
  const v = link.st.vfo[state.trx] ? link.st.vfo[state.trx][0] : null;
  if (!v || !n) { return; }
  vfoSenden(Math.max(rastSchritt(v, kFeinHz, n), 100000));
}
let radPixel = 0, radZuletzt = 0;
$('scope').addEventListener('wheel', (e) => {
  e.preventDefault();
  // Am Mac macht das System aus Shift+Rad ein waagrechtes Rad (deltaX).
  const shiftRad = e.shiftKey && !e.deltaY && istNb();
  const dy = shiftRad ? e.deltaX : e.deltaY;
  if (!shiftRad && Math.abs(e.deltaX) > Math.abs(e.deltaY)) { return; }
  let n = 0;
  if (e.deltaMode === 0) {             // Pixel (Trackpad, die meisten Maeuse)
    radPixel += -dy;
    n = Math.trunc(radPixel / 15);
    radPixel -= n * 15;
  } else {                             // Zeilen/Seiten: ein Schritt je Ereignis
    n = dy < 0 ? 1 : (dy > 0 ? -1 : 0);
  }
  n = Math.max(-1, Math.min(1, n));
  if (!n) { return; }
  const jetzt = performance.now();
  if (jetzt - radZuletzt < 50) { return; }
  radZuletzt = jetzt;
  // Runde 56: ueber dem dBm-Streifen stellt das Rad den Bereich wie
  // SpectrumWidget::wheelEvent (stripX, my < specH): je Raste 5 dB, nach
  // oben enger, der Boden bleibt, 10..200 dB.
  if (istNb()) {
    const rp = pan.getBoundingClientRect();
    const x = e.clientX - rp.left, y = e.clientY - rp.top;
    if (rp.width && x >= rp.width * achseAnteil() && y >= 0 && y < (panHoehe - 32) * rp.height / panHoehe) {
      const alt = nbDeckeDb || NB_SPANNE_DB;
      const neu = Math.max(10, Math.min(200, alt - n * 5));
      if (neu !== alt) { nbDecke(neu - alt); }
      return;
    }
  }
  if (e.ctrlKey || e.metaKey) { spanneStufe(n > 0 ? -1 : +1); return; }
  if (e.shiftKey && istNb()) { nbVersatz(n > 0 ? 5 : -5); return; }
  rastAbstimmen(n);
}, { passive: false });
// ── Tastenkuerzel wie Longpath (Runde 41) ─────────────────────────────
//
// Die Grundbelegung aus HotKeyActionList.cpp (Martin hat nichts umbelegt,
// HotKeys/Binding fehlt in seinen Einstellungen) und die Wirkung aus
// MainWindowHotKeyTargets.cpp. Ohne Senden: Leertaste, Ctrl+Shift+M,
// Ctrl+T und die F-Tasten (Sprachspeicher) bleiben bewusst ohne Wirkung.
// Ohne `\`` (naechste Scheibe): die App kennt nur eine.
const MODUS_GANG = ['usb', 'lsb', 'cw', 'am', 'sam', 'nfm', 'dsb', 'digu', 'digl', 'drm'];
// Hinweis wie StatusToast (MainWindow::showToast, Info): 380 breit, rechts
// 20 und unten 60 vom Fensterrand, gestapelt mit 8 Abstand, 3 s; derselbe
// Text noch auf dem Schirm startet nur seine Uhr neu. Klick schliesst.
const hinweise = [];
function hinweisStapeln() {
  let unten = 60;
  for (let i = hinweise.length - 1; i >= 0; i--) {
    hinweise[i].el.style.bottom = unten + 'px';
    unten += hinweise[i].el.offsetHeight + 8;
  }
}
function hinweisZeigen(text, ms = 3000) {
  const weg = (h) => { clearTimeout(h.uhr); h.el.remove(); hinweise.splice(hinweise.indexOf(h), 1); hinweisStapeln(); };
  const da = hinweise.find((h) => h.text === text);
  if (da) { clearTimeout(da.uhr); da.uhr = setTimeout(() => weg(da), ms); return; }
  const el = document.createElement('div');
  el.className = 'lpHinweis';
  el.title = 'Click to dismiss';
  el.textContent = text;
  const h = { text, el };
  el.addEventListener('click', () => weg(h));
  document.body.appendChild(el);
  hinweise.push(h);
  h.uhr = setTimeout(() => weg(h), ms);
  hinweisStapeln();
}
function schrittGehen(richtung) {
  // stepTuneStep: eine Stufe weiter, an den Enden stehen bleiben, und in
  // jedem Fall der Hinweis mit dem Schritt.
  const i = SCHRITTE.findIndex(([hz]) => hz === kFeinHz);
  const j = i < 0 ? (richtung > 0 ? SCHRITTE.length - 1 : 0) : Math.max(0, Math.min(SCHRITTE.length - 1, i + richtung));
  schrittSetzen(SCHRITTE[j][0]);
  const hz = SCHRITTE[j][0];
  hinweisZeigen(hz >= 1000 ? `Tune step ${hz / 1000} kHz` : `Tune step ${hz} Hz`);
}
function pilleGehen(liste, richtung, umlauf) {
  // walkFilter/stepTuneStep: vom aktiven Eintrag einen weiter; ohne
  // aktiven der erste bzw. letzte (steppedIndex).
  const alle = [...liste].filter((c) => !c.classList.contains('more') && c.id !== 'sperre');
  if (!alle.length) { return; }
  const i = alle.findIndex((c) => c.classList.contains('on'));
  let j = i < 0 ? (richtung > 0 ? 0 : alle.length - 1) : i + richtung;
  if (umlauf) { j = (j + alle.length) % alle.length; }
  else if (j < 0 || j >= alle.length) { return; }
  alle[j].click();
}
function modusGehen(richtung) {
  const s = link.st, jetzt = (s.mode[state.trx] || '').toLowerCase();
  const gang = MODUS_GANG.filter((m) => !s.modes.length || s.modes.some((x) => x.toLowerCase() === m));
  if (!gang.length) { return; }
  const i = gang.indexOf(jetzt);
  const j = i < 0 ? (richtung > 0 ? 0 : gang.length - 1) : (i + richtung + gang.length) % gang.length;
  link.send(`modulation:${state.trx},${gang[j]}`);
}
function bandGehen(richtung) {
  // walkBand: das naechste Band, dessen Unterkante ueber (bzw. dessen
  // Oberkante unter) der Frequenz liegt; am Ende rundum.
  const f = link.st.vfo[state.trx] ? link.st.vfo[state.trx][0] : 0;
  let b = richtung > 0 ? BAENDER.find((x) => x.von > f) : [...BAENDER].reverse().find((x) => x.bis < f);
  if (!b) { b = richtung > 0 ? BAENDER[0] : BAENDER[BAENDER.length - 1]; }
  bandDruecken(b);
}
function dspKuerzel(art) {
  const el = $('dsp').querySelector(`[data-art="${art}"]`);
  if (el) { el.click(); }
}
document.addEventListener('keydown', (e) => {
  if (e.ctrlKey || e.metaKey || e.altKey || e.repeat && !/^Arrow/.test(e.key)) { return; }
  const t = e.target;
  if (t && (t.isContentEditable || /^(INPUT|TEXTAREA|SELECT)$/.test(t.tagName))) { return; }
  if (document.querySelector('.dtFlyout')) { return; }   // offene Tafel hat Vorrang
  const k = e.key, num = e.code && e.code.startsWith('Numpad');
  let tat = null;
  if (k === 'ArrowRight' || k === 'ArrowLeft') {
    if (e.shiftKey && !istNb()) { return; }   // wie vor Runde 41
    const n = (k === 'ArrowRight' ? 1 : -1) * (e.shiftKey ? 10 : 1);
    tat = () => rastAbstimmen(n);
  } else if (e.shiftKey || !istNb()) {
    return;   // die uebrigen Kuerzel nur am Notebook (wie Longpath am Mac)
  } else if (k === 'ArrowUp' || (num && k === '+')) {
    tat = () => afSetzen(state.afPct + 5);           // kVolumeStep
  } else if (k === 'ArrowDown' || (num && k === '-')) {
    tat = () => afSetzen(state.afPct - 5);
  } else if (num && k === '*') {
    tat = () => $('stationLs').click();
  } else {
    tat = {
      ']': () => schrittGehen(1),
      '[': () => schrittGehen(-1),
      l: () => { const zu = !vfoGesperrt(); $('sperre').click(); hinweisZeigen(zu ? 'Slice A locked.' : 'Slice A unlocked.'); },
      b: () => pilleGehen($('filters').children, 1, true),
      v: () => pilleGehen($('filters').children, -1, true),
      u: () => $('stationLs').click(),
      j: () => bandGehen(1),
      h: () => bandGehen(-1),
      x: () => modusGehen(1),
      z: () => modusGehen(-1),
      '=': () => spanneStufe(-1),
      '-': () => spanneStufe(1),
      r: () => dspKuerzel('nr'),
      e: () => dspKuerzel('nb'),
      a: () => dspKuerzel('anf'),
      i: () => $('ritAn').click(),
      o: () => $('xitAn').click(),
    }[k.length === 1 ? k.toLowerCase() : k] || null;
  }
  if (!tat || !link.ready) { return; }
  e.preventDefault();
  tat();
});
$('feinAuf').addEventListener('click', () => feinschritt(+kFeinHz));
// Die Tasten liegen IM Bild. Ohne das hier begaenne jeder Druck zugleich
// einen Abstimmwisch darunter, und das Bild fröre fuer die Dauer ein.
['pointerdown', 'pointerup', 'pointermove'].forEach(ev =>
  $('feinschritt').addEventListener(ev, (e) => e.stopPropagation()));

$('scope').addEventListener('pointerdown', (e) => {
  zeiger.set(e.pointerId, e.clientX);
  if (zeiger.size === 2) {
    const [a, b] = [...zeiger.values()];
    kneifVon = Math.abs(a - b);
    kneifSpanne = state.spanneHz > 0 ? state.spanneHz : (link.st.iqRate || 48000);
    wischVon = null;              // kein Abstimmen waehrend des Kneifens
    wischAktiv = false;
  }
}, { passive: true });

$('scope').addEventListener('pointermove', (e) => {
  if (!zeiger.has(e.pointerId)) { return; }
  zeiger.set(e.pointerId, e.clientX);
  if (zeiger.size !== 2 || !kneifVon) { return; }
  const [a, b] = [...zeiger.values()];
  const jetzt = Math.abs(a - b);
  if (jetzt < 20) { return; }

  // Bezug ist der ANFANG der Geste, nicht das vorige Ereignis.
  //
  // Hier stand `spanneSetzen(state.spanneHz * (kneifVon / jetzt))` und
  // danach `kneifVon = jetzt`. Damit war das Verhaeltnis bei jedem
  // Mausbericht rund 1,001 — die gerechnete Spanne lag also immer dicht an
  // der aktuellen, rastete auf denselben Wert ein, und `spanneSetzen` stieg
  // bei `neu === state.spanneHz` sofort wieder aus. Weil der Bezugspunkt
  // zugleich nachgezogen wurde, konnte sich auch nichts aufsummieren: die
  // Geste konnte RECHNERISCH nie etwas bewirken, egal wie weit die Finger
  // auseinandergingen. Betreiber am 2026-10-02: "man sollte mit beiden
  // finger auseinanderziehen alles vergroessern koennen".
  //
  // Mit festem Anfangsbezug waechst das Verhaeltnis mit der Geste, und die
  // naechste Raststufe wird erreicht, sobald die Finger weit genug sind.
  //
  // Auseinander = naeher heran = kleinere Spanne.
  spanneSetzen(kneifSpanne * (kneifVon / jetzt));
}, { passive: true });

['pointerup', 'pointercancel', 'pointerleave'].forEach(ev =>
  $('scope').addEventListener(ev, (e) => {
    zeiger.delete(e.pointerId);
    if (zeiger.size < 2) { kneifVon = 0; kneifSpanne = 0; }
  }, { passive: true }));

// Untergrenze knapp unter 160 m, Obergrenze knapp ueber 23 cm. Was
// ausserhalb liegt, ist ein Tippfehler und kein Wunsch — lieber nichts tun
// als das Funkgeraet irgendwohin schicken.
const kQsyMin = 1600000, kQsyMax = 1300000000;

// ── Frequenz eintippen (2026-10-02) ─────────────────────────────────────────
//
// Betreiber: "man sollte durch anklicken der frequenz die genaue frequenz
// aendern koennen". Wischen und Tippen ins Bild treffen auf ein paar hundert
// Hertz genau — fuer eine verabredete Frequenz ist das nichts.
//
// Die Eingabe nimmt alles an, was ein Funker hinschreibt, und raet NICHT:
//   7.134.600  Punkte als Tausender (so steht es am Pult)  -> Hertz
//   7134.6     eine Zahl mit Rest                          -> Kilohertz
//   7.1346     kleine Zahl                                 -> Megahertz
// Mehr als ein Punkt kann kein Komma sein, also sind es Tausender. Bleibt
// ein einzelner Punkt, entscheidet die Groesse — eindeutig, weil kein
// Amateurband bei 7 kHz und keines bei 7 MHz ... als Kilohertz gelesen in
// Reichweite liegt.
function hzAusEingabe(roh) {
  const t = (roh || '').trim().replace(/\s|'/g, '').replace(/,/g, '.');
  if (!t || !/^[0-9.]+$/.test(t)) { return null; }

  // Mehr als ein Punkt kann kein Komma sein — das sind Tausendertrenner, wie
  // sie am Pult stehen. Dann ist die Zahl schon in Hertz und es gibt nichts
  // zu raten.
  if ((t.match(/\./g) || []).length > 1) {
    const hz = parseInt(t.replace(/\./g, ''), 10);
    return (hz >= kQsyMin && hz <= kQsyMax) ? hz : null;
  }

  const z = parseFloat(t);
  if (!isFinite(z) || z <= 0) { return null; }

  // Sonst: die ERSTE Deutung nehmen, die auf einem Funkband landen kann.
  //
  // Eine Schwelle auf die blosse Groesse reicht nicht. Der erste Versuch hier
  // las alles ab 100000 als Hertz — damit wurde aus "144300" (jeder meint
  // 144,300 MHz) sang- und klanglos 144 Kilohertz. Umgekehrt muss "7134600"
  // Hertz bleiben. Beides zugleich kann keine feste Grenze, die Reihenfolge
  // Hz -> kHz -> MHz dagegen schon: sie trifft genau eine davon, weil die
  // anderen weit ausserhalb jedes Bandes liegen.
  for (const faktor of [1, 1000, 1e6]) {
    const hz = Math.round(z * faktor);
    if (hz >= kQsyMin && hz <= kQsyMax) { return hz; }
  }
  return null;
}

// ── Spots im Bild (2026-10-05) ────────────────────────────────────────────
//
// Longpath kennt Cluster, RBN und POTA; die App zeigte davon nichts. Mit
// `spots:<rx>` liefert es die Spots im SICHTBAREN Ausschnitt -- gefiltert
// dort, nicht hier: im SpotModel liegen auch die Hunderte, die RBN in einer
// guten Stunde meldet, und die wuerden dieselbe Steuerleitung verstopfen,
// die Frequenz, Betriebsart und den Abbruch eines Sendewunsches traegt.
//
// EINMALIGE ABFRAGE, kein Abonnement. Gefragt wird beim Verbinden, danach
// alle paar Sekunden, und nach einem Frequenzwechsel einmal zusaetzlich --
// dann hat sich der Ausschnitt verschoben und die alten Marken sitzen falsch.
const spotSammler = new Sammelstelle();
let spotZeilen = [];      // zuletzt vollstaendig empfangene Liste
// Runde 103: Am Mac legt Longpath seine FT8-Funde ins SpotModel -- sie stehen
// als Marken im Panadapter und in der Spot List, nicht nur in der FT8-Liste.
// Dekodiert die App selbst (Flex-Bruecke, Runde 102), gilt dasselbe fuer ihre
// Funde. Schickt Longpath eigene (Quelle LONGPATH), gelten nur diese.
function alleSpots() {
  if (spotZeilen.some((z) => z && z.quelle === FT8_QUELLE)) { return spotZeilen; }
  const lokal = ft8Lokal.spotZeilen(FT8_QUELLE, link.st.vfo[state.trx] ? link.st.vfo[state.trx][0] : 0, link.st.meinRuf);
  return lokal.length ? spotZeilen.concat(lokal) : spotZeilen;
}
// Runde 85: Spots je Quelle im ⚙ (PanadapterApplet::addSpotSourceMenu,
// SpotSourceVisible/<Quelle>) -- nur das Bild, die Spot List zeigt alle.
const spotsSichtbar = () => {
  const aus = (anzeigeOpt.spotsAus || []);
  const alle = alleSpots();
  return aus.length ? alle.filter((z) => !aus.includes((z.quelle || '').toUpperCase())) : alle;
};
let spotMarken = [];
let spotGruppen = [];     // die "+N"-Abzeichen: { kasten, spots }      // daraus gerechnet, in Canvas-Einheiten
let spotFrist = null;

/** Alle so viele Millisekunden nachfragen, solange die Verbindung steht. */
const kSpotTakt = 12000;
/** Nach einem Frequenzwechsel: nicht sofort, sonst fragt jeder Zwischenstand
 *  beim Drehen des Knopfes eine eigene Liste an. */
const kSpotNachQsy = 700;

function spotsHolen() {
  if (!link.ready) { return; }
  spotSammler.beginnen();
  link.send(`spots:${state.trx}`);
}

function spotsBaldHolen(verzug = kSpotNachQsy) {
  clearTimeout(spotFrist);
  spotFrist = setTimeout(spotsHolen, verzug);
}

link.addEventListener('spotzeile', (e) => {
  spotSammler.zeile(spotLesen((e.detail || {}).args || []));
});

link.addEventListener('spotsende', (e) => {
  const d = e.detail || {};
  if (d.anzahl === null || d.anzahl === undefined) {
    // `spots_err:` heisst "kann ich gerade nicht", nicht "da ist nichts".
    // Die alten Marken stehen lassen waere falsch (sie koennten zu einem
    // anderen Ausschnitt gehoeren), eine leere Liste zeigen auch -- aber
    // leer ist die ehrlichere von beiden: nichts zu behaupten.
    spotSammler.abschluss(-1);
    spotZeilen = [];
    return;
  }
  const liste = spotSammler.abschluss(d.anzahl);
  // null heisst: es fehlen Zeilen. Dann die alte Liste behalten statt eine
  // halbe zu zeigen -- eine kuerzere Liste sieht aus wie ein leereres Band.
  if (liste) { spotZeilen = liste; }
});

setInterval(() => { if (link.ready) { spotsHolen(); } }, kSpotTakt);

// ── FT8-Liste (2026-11-26) ──────────────────────────────────────────────────
//
// Dieselben Spotzeilen wie die Marken, gefiltert auf Longpaths eigene FT8/FT4-
// Funde (spots.js: ft8Liste). Kein eigener Abruf: eine zweite Abfrage waere
// eine zweite Wahrheit ueber dasselbe Band. Das Alter laeuft zwischen zwei
// Abrufen sekundengenau weiter, damit die Liste nicht in 12-s-Spruengen altert.
//
// Antippen hebt die Station im Panadapter hervor (20 s). Es stimmt NICHT ab
// und sendet nichts -- anrufen hiesse senden, und Senden bleibt gesperrt.
let ft8Abruf = 0;                 // wann die Liste zuletzt ankam
let ft8Markiert = null;           // { ruf, bis }
const kFt8Hervor = 20000;
function ft8MarkiertIst(ruf) {
  return !!(ft8Markiert && ft8Markiert.ruf === ruf && performance.now() < ft8Markiert.bis);
}
// ── Speicherkanaele (2026-11-30) ───────────────────────────────────────────
// Die Speicher des Geraets. An der Flex sind es ihre eigenen (die Bruecke
// liest `memory <nr> …` und stimmt beim Abruf die eigene Scheibe ab); ein
// Longpath ohne memory_list: schweigt, dann bleibt das Feld unsichtbar.
const mem = { zeilen: [], sammeln: [], gewaehlt: null };
function memHolen() { if (link.ready) { mem.sammeln = []; link.send('memory_list:'); } }
link.addEventListener('ready', () => setTimeout(memHolen, 1200));
link.addEventListener('memzeile', (e) => {
  const a = (e.detail || {}).args || [];
  const nr = parseInt(a[0], 10), hz = parseInt(a[1], 10);
  if (Number.isFinite(nr) && hz > 0) {
    mem.sammeln.push({ nr, hz, mode: a[2] || '', name: a.slice(3).join(',') });
  }
});
link.addEventListener('memende', () => { mem.zeilen = mem.sammeln; mem.sammeln = []; zeichneMem(); });
link.addEventListener('memok', (e) => {
  mem.gewaehlt = (e.detail || {}).nr; $('memMeldung').textContent = ''; zeichneMem();
});
link.addEventListener('memfehler', (e) => {
  $('memMeldung').textContent = 'Speicher: ' + (((e.detail || {}).text) || 'abgelehnt');
});
const memOffen = () => { try { return localStorage.getItem('handfunke.memoffen') === '1'; } catch (e) { return false; } };
$('memKopf').addEventListener('click', () => {
  const offen = !$('memFeld').classList.contains('offen');
  try { localStorage.setItem('handfunke.memoffen', offen ? '1' : '0'); } catch (e) {}
  if (offen) { memHolen(); }
  zeichneMem();
});
$('memListe').addEventListener('click', (e) => {
  const z = e.target.closest('.memZ');
  if (!z || !link.ready) { return; }
  if (vfoGesperrt()) { sperreAnstossen(); return; }
  link.send(`memory_recall:${state.trx},${z.dataset.nr}`);
});
function zeichneMem() {
  const feld = $('memFeld');
  // Leer am Telefon weg; am Notebook steht die Tabelle trotzdem (stil.css,
  // Runde 111: #memFeld[hidden] im Reiter Mem).
  feld.hidden = mem.zeilen.length === 0;
  feld.classList.toggle('offen', memOffen());
  $('memAnzahl').textContent = mem.zeilen.length ? String(mem.zeilen.length) : '';
  const esc = (t) => String(t).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
  $('memListe').innerHTML = mem.zeilen.map((z) =>
    `<div class="memZ${z.nr === mem.gewaehlt ? ' an' : ''}" role="listitem" data-nr="${z.nr}">` +
    `<span class="memNr">${z.nr}</span><b>${z.name ? esc(z.name) : '<i class="memOhne">—</i>'}</b>` +
    `<span class="memF">${(z.hz / 1e6).toFixed(4)}</span><span class="memM">${esc(z.mode.toUpperCase())}</span>` +
    // Notebook (Runde 38): RX Freq mit sechs Stellen wie MemoryList.
    `<span class="memF6">${(z.hz / 1e6).toFixed(6)}</span></div>`
  ).join('');
  // Runde 111: die gewaehlte Zeile ausgeschrieben wie die Leiste unter der
  // Tabelle im MemoryDialog (GROUP · NAME · FREQUENCY F6 · COMMENTS).
  // Gruppe und Kommentar meldet TCI nicht: Strich, wie der Mac bei leer.
  const w = mem.zeilen.find((z) => z.nr === mem.gewaehlt);
  const setz = (id, t) => { const e = $(id); if (e && e.textContent !== t) { e.textContent = t; } };
  setz('memLGruppe', '—');
  setz('memLName', w && w.name ? w.name : '—');
  setz('memLFreq', w ? (w.hz / 1e6).toFixed(6) : '—');
  setz('memLKomm', '—');
}

const ft8Offen = () => { try { return localStorage.getItem('handfunke.ft8offen') === '1'; } catch (e) { return false; } };
$('ft8Kopf').addEventListener('click', () => {
  const offen = !$('ft8Feld').classList.contains('offen');
  try { localStorage.setItem('handfunke.ft8offen', offen ? '1' : '0'); } catch (e) {}
  zeichneFt8();
});
$('ft8Liste').addEventListener('click', (e) => {
  // Die Peilungszeile mit den Knoepfen haengt UNTER der Stationszeile, nicht
  // in ihr -- beide tragen darum das Rufzeichen.
  const z = e.target.closest('.ft8Z, .ft8Peil');
  if (!z) { return; }
  // Der Knopf in der gewaehlten Zeile dreht -- ueber denselben Weg wie die
  // Rotorscheibe (Sicherung waehlen, dann bestaetigen, rotor_to). Er waehlt
  // die Zeile nicht ab.
  const knopf = e.target.closest('.ft8Dreh');
  if (knopf) { wegDrehen(knopf); return; }
  if (z.classList.contains('ft8Peil')) { return; }
  ft8Markiert = ft8MarkiertIst(z.dataset.ruf) ? null
    : { ruf: z.dataset.ruf, bis: performance.now() + kFt8Hervor };
  if (ft8Markiert) { peilungFragen(ft8Markiert.ruf); }
  zeichneFt8();
});

/** KURZ/LANG gedrueckt (FT8-Zeile oder Rotorfeld): Ziel waehlen und drehen. */
function wegDrehen(knopf) {
  const g = Number(knopf.dataset.grad);
  if (knopf.disabled || !Number.isFinite(g)) { return; }
  if (!rotorSicherung.gilt(performance.now()) || rotorSicherung.ziel !== g) {
    rotorSicherung.waehle(g, performance.now());
  }
  rotorZeichnen();              // gibt den Knopf erst frei
  $('rotorDreh').click();
}

// ── Peilung zum Rufzeichen (2026-11-26) ─────────────────────────────────────
// Longpath rechnet sie (rotor_peilung: -> cty.dat, Mitte des Landes, vom
// eigenen Locator aus; dieselbe Zahl wie zuerst am Mac). Sie WAEHLT nur ein
// Ziel auf der Rotorscheibe, wenn es einen Rotor gibt; gedreht wird erst mit
// dem Knopf, und der Server prueft dabei wie immer die Freigabe.
const ft8Peilungen = new Map();   // ruf -> {grad, km, land} | {fehler}
function peilungFragen(ruf) {
  const p = ft8Peilungen.get(ruf);
  if (p && p.grad !== undefined) { peilungAnwenden(p); return; }
  if (link.ready) { link.send(`rotor_peilung:${ruf}`); }
}
function peilungAnwenden(p) {
  if (!rotorFeldAn) { return; }
  if (istLocator(p.ruf) && p.quelle !== 'locator') { return; }   // altes Longpath
  if (!ft8MarkiertIst(p.ruf) && p.ruf !== rotorRufGefragt) { return; }
  // Vorgewaehlt wird der Weg, den der Drehbereich erlaubt -- bei Martin ist
  // der Osten zu (Berg), nach Japan geht es nur ueber den langen Weg.
  const ziel = p.kurzFrei ? p.grad : (p.langFrei ? p.lang : null);
  if (ziel === null) { return; }
  rotorSicherung.waehle(ziel, performance.now());
  $('rotorMeldung').classList.remove('warn');
  $('rotorMeldung').textContent = '';
  rotorZeichnen();
}
link.addEventListener('peilung', (e) => {
  const p = peilungLesen((e.detail || {}).args || []);
  if (!p) { return; }
  ft8Peilungen.set(p.ruf, p);
  peilungAnwenden(p);
  zeichneFt8();
  rotorPeilZeichnen();
});
link.addEventListener('peilungfehler', (e) => {
  const a = (e.detail || {}).args || [];
  const ruf = (a[0] || '').trim().toUpperCase();
  if (!ruf) { return; }
  ft8Peilungen.set(ruf, { ruf, fehler: (a[1] || 'unbekannt').trim() });
  zeichneFt8();
  rotorPeilZeichnen();
});

// ── Rotor per Rufzeichen oder Locator (2026-11-27) ──────────────────────────
// Im Rotorfeld eintippen (oder eine Spot-Schrift im Bild antippen): Longpath
// peilt -- Rufzeichen ueber cty.dat (Mitte des Landes), Locator genau --, der
// erlaubte Weg wird auf der Scheibe vorgewaehlt. Gedreht wird erst mit KURZ/
// LANG oder dem Knopf; was der Drehbereich nicht erlaubt (der Berg im Osten),
// steht gesperrt da. Dieselbe Abfrage und derselbe Speicher wie die FT8-Liste.
let rotorRufGefragt = '';
function rotorPeilen(text) {
  const ruf = rufEingabe(text);
  rotorRufGefragt = ruf;
  if (!ruf) { rotorPeilZeichnen(); return; }
  if ($('rotorRufFeld').value !== ruf) { $('rotorRufFeld').value = ruf; }
  const p = ft8Peilungen.get(ruf);
  if (p && p.grad !== undefined) { peilungAnwenden(p); }
  else {
    ft8Peilungen.delete(ruf);          // ein alter Fehler soll neu gefragt werden
    if (link.ready) { link.send(`rotor_peilung:${ruf}`); }
  }
  rotorPeilZeichnen();
}
function rotorPeilZeichnen() {
  const el = $('rotorPeil');
  const ruf = rotorRufGefragt;
  if (!ruf) { el.hidden = true; el.innerHTML = ''; return; }
  const p = ft8Peilungen.get(ruf);
  let html;
  if (!p) {
    html = `<span class="pText"><b>${ruf}</b><i>${link.ready ? 'Peilung wird gefragt …' : 'keine Verbindung'}</i></span>`;
  } else if (p.fehler) {
    html = `<span class="pText"><b>${ruf}</b><i>keine Peilung — ${p.fehler}</i></span>`;
  } else if (istLocator(ruf) && p.quelle !== 'locator') {
    // Ein Longpath vor 2026-11-27 kennt keine Locator und peilt "PM95" wie
    // ein Rufzeichen ueber cty.dat -- eine Zahl, die nach etwas aussieht und
    // falsch ist. Dann lieber keine Knoepfe.
    html = `<span class="pText"><b>${ruf}</b><i>Locator kennt erst ein neueres Longpath</i></span>`;
  } else {
    // Oben WAS gepeilt wurde, darunter wie weit und wie genau. Das Rufzeichen
    // steht schon im Feld; die Tausender mit Punkt wie ueberall hier.
    const oben = p.quelle === 'locator' ? `Locator ${ruf}` : (p.land || ruf);
    const km = p.km !== null ? String(p.km).replace(/\B(?=(\d{3})+(?!\d))/g, '.') + ' km · ' : '';
    const wie = p.quelle === 'locator' ? 'genau' : 'Landesmitte';
    const knopf = (g, name, frei) => `<button type="button" class="ft8Dreh" data-grad="${g}"` +
      `${frei ? '' : ' disabled title="ausserhalb des Drehbereichs"'}>${name} ${g}°</button>`;
    html = `<span class="pText"><b>${oben}</b><i>${km}${wie}</i></span>` +
      `<span class="ft8Wege">${knopf(p.grad, 'KURZ', p.kurzFrei)}${knopf(p.lang, 'LANG', p.langFrei)}</span>`;
  }
  if (el.dataset.bau !== html) { el.dataset.bau = html; el.innerHTML = html; }
  el.hidden = false;
}
$('rotorRufFeld').addEventListener('keydown', (e) => {
  if (e.key === 'Enter') { e.preventDefault(); rotorPeilen($('rotorRufFeld').value); $('rotorRufFeld').blur(); }
});
$('rotorPeilen').addEventListener('click', () => rotorPeilen($('rotorRufFeld').value));
$('rotorRufFeld').addEventListener('input', () => {
  // Wer weitertippt, meint etwas anderes: die alte Zeile weg.
  if (rufEingabe($('rotorRufFeld').value) !== rotorRufGefragt) { rotorRufGefragt = ''; rotorPeilZeichnen(); }
});
$('rotorPeil').addEventListener('click', (e) => {
  const knopf = e.target.closest('.ft8Dreh');
  if (knopf) { wegDrehen(knopf); }
});
function peilungZeile(ruf) {
  const p = ft8Peilungen.get(ruf);
  if (!p) { return `<div class="ft8Peil" data-ruf="${ruf}">Peilung wird gefragt …</div>`; }
  if (p.fehler) { return `<div class="ft8Peil" data-ruf="${ruf}">keine Peilung — ${p.fehler}</div>`; }
  const text = (p.km !== null ? `${p.km} km` : '') + (p.land ? ` · ${p.land}` : '');
  // Kurzer und langer Weg je ein Knopf; was der Drehbereich nicht erlaubt,
  // steht da, ist aber gesperrt -- man soll sehen, WARUM nicht gedreht wird.
  const knopf = (g, name, frei) => `<button type="button" class="ft8Dreh" data-grad="${g}"` +
    `${frei ? '' : ' disabled title="ausserhalb des Drehbereichs"'}>${name} ${g}°</button>`;
  const knoepfe = rotorFeldAn
    ? `<span class="ft8Wege">${knopf(p.grad, 'KURZ', p.kurzFrei)}${knopf(p.lang, 'LANG', p.langFrei)}</span>`
    : `<span>${p.grad}° · lang ${p.lang}°</span>`;
  return `<div class="ft8Peil" data-ruf="${ruf}"><span>${text}</span>${knoepfe}</div>`;
}
// ── Sicht wie Ft8Applet (Runde 105) ─────────────────────────────────────
// Die sechs Pillen aus Ft8Applet::buildUI (sichtReihe) und dieselbe
// Regel wie Ft8Applet::inSicht: eine Zeile an mich kommt durch jede Sicht.
// „New grid" und „My freq" (Runde 117) lesen die Felder 13/14, die Longpath
// seit 2026-12-08 schickt (ohne sie: kein neues Grid, Sendeton 1500 wie
// Ft8Applet). kRxFensterHz = 50 wie dort. „Clear" leert wie m_zeilen.clear():
// was davor kam, bleibt weg, Neues kommt wieder.
let ft8Sicht = (() => { try { return localStorage.getItem('handfunke.ft8Sicht') || 'alles'; } catch (e) { return 'alles'; } })();
let ft8GeleertMs = 0;
function ft8InSicht(x) {
  if (x.anMich) { return true; }
  if (ft8Sicht === 'anmich') { return false; }
  if (ft8Sicht === 'cq') { return /^CQ\b/i.test(x.nachricht || ''); }
  if (ft8Sicht === 'land') { return x.farbe === '#d4a23c'; }
  if (ft8Sicht === 'grid') { return !!x.neuesGrid; }
  if (ft8Sicht === 'freq') { return x.df !== null && Math.abs(x.df - (x.sendeTon ?? 1500)) <= 50; }
  return true;
}
document.querySelectorAll('#ft8Sicht [data-sicht]').forEach((b) => {
  b.classList.toggle('on', b.dataset.sicht === ft8Sicht);
  b.addEventListener('click', (e) => {
    e.stopPropagation();
    ft8Sicht = b.dataset.sicht;
    try { localStorage.setItem('handfunke.ft8Sicht', ft8Sicht); } catch (err) { /* privat */ }
    document.querySelectorAll('#ft8Sicht [data-sicht]').forEach((k) => k.classList.toggle('on', k === b));
    zeichneFt8();
  });
});
// Mit ft8_fund steht je Zeile der Periodenbeginn; deren Funde kommen erst
// ~13 s spaeter. „Clear" leert darum bis zur juengsten GEZEIGTEN Periode --
// was danach kommt, auch aus der laufenden, erscheint (Gegenlesen 08.12.).
let ft8GeleertPeriodeMs = -Infinity;
$('ft8Leeren').addEventListener('click', (e) => {
  e.stopPropagation(); ft8GeleertMs = Date.now();
  const f = link.st.ft8Funde;
  if (f.length) { ft8GeleertPeriodeMs = Math.max(...f.map((x) => x.t * 1000)); }
  zeichneFt8();
});
const dfText = (df) => df === null ? '—'
  : (df > 0 ? '+' : df < 0 ? '\u2212' : '\u00b1') + Math.abs(df) + ' Hz';
// Die Fundliste wie am Mac (2026-12-08): schickt Longpath `ft8_fund:`,
// steht jede Dekodierung als eigene Zeile da (Ft8Applet::merkeZeile) --
// der QSO-Verlauf CQ, Rapport, RR73 ist zu lesen, und die UTC ist der
// genaue Periodenbeginn, auch bei FT4/FT2. Neueste zuerst wie ft8Liste.
function ft8AusStrom() {
  const jetzt = Date.now() / 1000;
  let sendeTon = null;
  for (const z of alleSpots()) { if (z && z.sendeTon !== null && z.sendeTon !== undefined) { sendeTon = z.sendeTon; break; } }
  const aus = [];
  for (let i = link.st.ft8Funde.length - 1; i >= 0; i--) {
    const f = link.st.ft8Funde[i];
    aus.push({ ruf: f.ruf, mode: f.modus, snr: f.snr, dt: f.dt, nachricht: f.msg, land: f.land,
               farbe: f.neuesLand ? '#d4a23c' : null, anMich: f.anMich, neuesGrid: f.neuesGrid,
               sendeTon, hz: f.mhz === null ? null : Math.round(f.mhz * 1e6), df: f.ton,
               alterSek: Math.max(0, jetzt - f.t), periodeMs: f.t * 1000 });
  }
  return aus;
}
// Die Uhr, wenn sie falsch geht -- wie Ft8Uhrversatz/zeigeUhrversatz
// (2026-12-08): je Periode der Median der DT (mindestens 2 Funde), die
// letzten 8 Perioden, ein Urteil erst ab 3; daraus der Median. Gilt nur
// fuer das Verfahren der juengsten Zeile. Im Normalfall steht NICHTS da.
const UHR_GRENZEN = { FT8: [0.80, 1.50], FT4: [0.25, 0.50], FT2: [0.70, 0.90] };
const UHR_FENSTER = { FT8: '\u22121.60 \u2026 +3.04', FT4: '\u22120.48 \u2026 +0.91', FT2: '\u22120.24 \u2026 +0.94' };
function median(w) {
  const a = [...w].sort((x, y) => x - y), m = a.length >> 1;
  return a.length % 2 ? a[m] : (a[m - 1] + a[m]) / 2;
}
function ft8Uhr() {
  const funde = link.st.ft8Funde;
  if (!funde.length) { return null; }
  const modus = funde[funde.length - 1].modus;
  const je = new Map();
  for (const f of funde) {
    if (f.modus !== modus || f.dt === null || !Number.isFinite(f.dt) || Math.abs(f.dt) > 10) { continue; }
    if (!je.has(f.t)) { je.set(f.t, []); }
    je.get(f.t).push(f.dt);
  }
  const perioden = [...je.keys()].sort((a, b) => a - b).filter((t) => je.get(t).length >= 2).slice(-8);
  if (perioden.length < 3) { return null; }
  const v = median(perioden.map((t) => median(je.get(t))));
  const [auff, schlecht] = UHR_GRENZEN[modus] || UHR_GRENZEN.FT8;
  if (Math.abs(v) < auff) { return null; }
  const zahl = (v >= 0 ? '+' : '\u2212') + Math.abs(v).toFixed(1) + ' s';
  return {
    text: Math.abs(v) >= schlecht ? `clock ${zahl} \u2014 decodes are being lost` : `clock ${zahl}`,
    titel: `Median time offset of the last ${perioden.length} periods: ${zahl}.\n\n` +
      `The decoder only searches a narrow window around zero (${UHR_FENSTER[modus] || UHR_FENSTER.FT8} s for ${modus}). ` +
      'A clock that is off does not kill reception at once \u2014 it takes the weak decodes first, then whole periods. ' +
      'From the inside that looks like a dead band.\n\nThis is your computer\'s clock, not the radio\'s. Longpath does not change it.',
  };
}
function zeichneFt8() {
  {
    // Statuszeile (R138): was Longpath oben im FT8-Fenster zeigt. Die
    // Bruecke kennt ft8_status nicht -- dann bleibt die Zeile weg.
    // FT8/FT4/FT2 im Kopf wie Ft8Applet (R139): eingerastet ist das
    // Verfahren, das gerade dekodiert -- die Digi-Pille oben, sonst die
    // juengste Zeile.
    const oben = document.querySelector('#modes .chip.digi.on');
    const funde = link.st.ft8Funde;
    const proto = oben && ['FT8', 'FT4', 'FT2'].includes(oben.textContent) ? oben.textContent
      : (funde.length ? funde[funde.length - 1].modus : '');
    document.querySelectorAll('#ft8Proto [data-proto]').forEach((b) => b.classList.toggle('on', b.dataset.proto === proto));
    // „Passes" (R142): steht da, sobald Longpath den Wert meldet.
    const pa = $('ft8Passes');
    if (pa) {
      const n = istNb() ? link.st.ft8Passes : null;
      pa.hidden = !n;
      const inp = pa.querySelector('input');
      if (n && document.activeElement !== inp && inp.value !== String(n)) { inp.value = String(n); }
    }
    const st = istNb() ? link.st.ft8Status : null, el = $('ft8Status');
    if (el) {
      el.hidden = !st;
      if (el.textContent !== (st || '')) { el.textContent = st || ''; }
    }
  }
  {
    const u = istNb() ? ft8Uhr() : null, el = $('ft8Uhr');
    if (el) {
      el.hidden = !u;
      const t = u ? u.text : '';
      if (el.textContent !== t) { el.textContent = t; el.title = u ? u.titel : ''; }
    }
  }
  const dial = link.st.vfo[state.trx] ? link.st.vfo[state.trx][0] : 0;
  const strom = istNb() && link.st.ft8Funde.length > 0;
  const nachlauf = (ft8Abruf && !strom) ? (performance.now() - ft8Abruf) / 1000 : 0;
  // Longpaths eigene Funde zuerst; die der App nur, wo Longpath keine
  // liefert (an der Flex-Bruecke). Je Rufzeichen gewinnt der jüngste.
  const roh = strom ? ft8AusStrom() : ft8Liste(alleSpots(), dial);
  const feld = $('ft8Feld');
  // Am Notebook steht das Panel in DIGU/DIGL auch ohne Funde da, mit
  // Spaltenkopf -- wie Ft8Applet, das an der Betriebsart haengt, nicht an
  // der Liste. Sonst (und am Telefon) nur, wenn es etwas zu zeigen gibt.
  const digi = /^dig[ul]$/i.test(link.st.mode[state.trx] || '');
  feld.hidden = roh.length === 0 && !(istNb() && digi);
  if (!roh.length) {
    if ($('ft8Liste').dataset.bau) { $('ft8Liste').dataset.bau = ''; $('ft8Liste').innerHTML = ''; }
    if ($('ft8Zahl').textContent !== '') { $('ft8Zahl').textContent = ''; }
    return;
  }
  // Sicht und Clear nur am Notebook: dort steht die Pillenreihe.
  const jetztMs = Date.now() - nachlauf * 1000;
  const geleert = istNb() ? roh.filter((x) => x.periodeMs !== undefined ? x.periodeMs > ft8GeleertPeriodeMs
    : jetztMs - x.alterSek * 1000 > ft8GeleertMs) : roh;
  const liste = istNb() ? geleert.filter(ft8InSicht) : roh;
  // Wie Ft8Applet::zeigeFundZahl: Liste, dann „N last" = Funde der
  // juengsten 15-s-Runde (gerechnet wie die UTC-Spalte). QSOs und
  // Wartende gehoeren zum Senden, das die App nicht hat.
  const runde = (x) => x.periodeMs !== undefined ? x.periodeMs : Math.floor((jetztMs - x.alterSek * 1000) / 15000);
  const juengste = geleert.length ? Math.max(...geleert.map(runde)) : null;
  const zuletzt = juengste === null ? 0 : geleert.filter((x) => runde(x) === juengste).length;
  // Feste Leerzeichen: wird es eng, bricht die Zeile nur vor „· N last".
  const zahl = (ft8Sicht === 'alles' ? geleert.length + '\u00a0decodes' : liste.length + '\u00a0of\u00a0' + geleert.length) +
    (juengste === null ? '' : ' \u00b7\u00a0' + zuletzt + '\u00a0last');
  if ($('ft8Zahl').textContent !== zahl) { $('ft8Zahl').textContent = zahl; }
  const offen = ft8Offen();
  feld.classList.toggle('offen', offen);
  $('ft8Chev').textContent = offen ? '▾' : '▸';
  // Stationen, nicht Zeilen: mit ft8_fund steht eine Station mehrmals da.
  const stationen = [...new Set(liste.map((x) => x.ruf))];
  const anzahl = stationen.length + (stationen.length === 1 ? ' Station' : ' Stationen');
  if ($('ft8Anzahl').textContent !== anzahl) { $('ft8Anzahl').textContent = anzahl; }
  const neu = stationen.slice(0, 3).join('  ');
  if ($('ft8Neu').textContent !== neu) { $('ft8Neu').textContent = neu; }
  // Nur neu schreiben, wenn sich die Zeilen selbst aendern. Das Alter allein
  // wird an Ort und Stelle nachgezogen: ein Neuschreiben jede Sekunde ersetzte
  // auch den Knopf, den der Finger gerade drueckt, und der Tipp ging verloren.
  // Notebook (Runde 47): wie Ft8Applet::zeichneListe -- die Zeilen werden
  // unten angehaengt, die Liste steht am Ende; die neueste ist also unten.
  const nbFt8 = istNb();
  const zeilen = nbFt8 ? [...liste].reverse() : liste;
  // Runde 68: bringt Longpath dB und Nachricht mit (spot_zeile Felder 8/9),
  // zeigt das Notebook die Zeile wie Ft8Applet::zeilentext -- UTC dB DT Freq
  // Message -- und faerbt wie haengeAn: CQ in kAmberText, ein neues Land
  // fett in der DXCC-Farbe (kBusyAmber). DT bringt Longpath seit
  // 7a9dcc441 mit (Feld 12); ein aelteres laesst die Spalte weg.
  const mitText = nbFt8 && liste.some((x) => x.nachricht);
  const mitDt = mitText && liste.some((x) => x.dt !== null && x.dt !== undefined);
  $('ft8Feld').classList.toggle('mitText', mitText);
  $('ft8Feld').classList.toggle('mitDt', mitDt);
  const dtText = (v) => (v === null || v === undefined) ? '' : (Object.is(v, -0) ? 0 : v).toFixed(1);
  const escT = (t) => String(t).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
  // Reihenfolge wie Ft8Applet::zeilenart: an mich vor neuem Land vor neuem
  // Grid (Runde 118, Feld 13) vor CQ.
  const art = (x) => x.anMich ? ' anmich' : x.farbe === '#d4a23c' ? ' land'
    : x.neuesGrid ? ' grid' : /^CQ\b/i.test(x.nachricht || '') ? ' cq' : '';
  // Mehrere Zeilen je Station (ft8_fund): die Peilung nur unter der juengsten.
  const letzte = new Map(); zeilen.forEach((x, i) => letzte.set(x.ruf, i));
  const html = zeilen.map((x, i) =>
    `<div class="ft8Z${ft8MarkiertIst(x.ruf) ? ' an' : ''}${mitText ? art(x) : ''}" role="listitem" data-ruf="${escT(x.ruf)}">` +
    `<b>${escT(x.ruf)}</b><span class="ft8M">${escT(x.mode)}</span>` +
    (mitText ? `<span class="ft8Db">${x.snr === null ? '' : x.snr}</span>` +
      (mitDt ? `<span class="ft8Dt">${dtText(x.dt)}</span>` : '') +
      // Ft8Applet::zeilentext: Nachricht auf 19 Zeichen, zwei Luft, Land.
      `<span class="ft8N">${escT(x.land ? (x.nachricht || x.ruf).padEnd(19) + '  ' + x.land : (x.nachricht || x.ruf))}</span>` : '') +
    `<span class="ft8Df">${dfText(x.df)}</span>` +
    `<span class="ft8A"></span>` +
    // Notebook (Runde 36): Spalten wie Ft8Applet — UTC und Freq (Tonabstand
    // in Hz, ohne Einheit). Am Telefon unsichtbar.
    `<span class="ft8U"></span><span class="ft8F">${x.df === null ? '' : x.df}</span></div>` +
    (ft8MarkiertIst(x.ruf) && letzte.get(x.ruf) === i ? peilungZeile(x.ruf) : '')).join('');
  const el = $('ft8Liste');
  if (el.dataset.bau !== html) {
    // Stand die Liste am Ende (oder ist sie neu), bleibt sie dort --
    // moveCursor(End) + ensureCursorVisible. Wer hochgescrollt hat, bleibt.
    const amEnde = !el.dataset.bau || el.scrollTop + el.clientHeight >= el.scrollHeight - 4;
    el.dataset.bau = html; el.innerHTML = html;
    if (nbFt8 && amEnde) { el.scrollTop = el.scrollHeight; }
  }
  const alter = el.querySelectorAll('.ft8A');
  const utc = el.querySelectorAll('.ft8U');
  const jetzt = Date.now();
  zeilen.forEach((x, i) => {
    const t = alterText(x.alterSek + nachlauf);
    if (alter[i] && alter[i].textContent !== t) { alter[i].textContent = t; }
    // Funduhrzeit wie im Ft8Applet: aus dem Alter zurueckgerechnet und auf
    // den Anfang der 15-s-Runde gelegt, damit sie nicht mitlaeuft.
    const d = x.periodeMs !== undefined ? new Date(x.periodeMs)
      : new Date(Math.floor((jetzt - (x.alterSek + nachlauf) * 1000) / 15000) * 15000);
    const u = [d.getUTCHours(), d.getUTCMinutes(), d.getUTCSeconds()].map((n) => String(n).padStart(2, '0')).join('');
    if (utc[i] && utc[i].textContent !== u) { utc[i].textContent = u; }
  });
}
link.addEventListener('spotsende', () => { ft8Abruf = performance.now(); zeichneFt8(); });
link.addEventListener('ft8status', () => zeichneFt8());
$('ft8Passes').querySelector('input').addEventListener('change', (e) => {
  const n = Math.max(1, Math.min(3, Math.round(Number(e.target.value)) || 2));
  e.target.value = String(n);
  if (link.ready) { link.send(`ft8_durchgaenge:${n};`); }
});
// ── Der FT8-Wasserfall wie Ft8Wasserfall (R140) ────────────────────────
//
// 0-3000 Hz, 4096 Punkte Hann, je Spalte die Spitze, Boden = 20-%-Quantil,
// 45 dB Spanne; oben ein Drittel Spektrum in kAmberText, darunter 120
// Zeilen Wasserfall in der Farbe des Mac (Rot 1.6v, Gruen 1.2v*170, Blau
// 70v). Die gruene Marke ist der Sendeton -- nur gezeigt: ein Klick setzt
// hier nichts, die App sendet nicht. Der Knopf „Waterfall" merkt sich die
// Wahl (Vorgabe an, wie Ft8/Wasserfall).
const F8WF_N = 4096, F8WF_ZEILEN = 120, F8WF_MAX_HZ = 3000;
// Wie am Mac (Ft8/Wasserfall, ft8_status_ist Feld 2), bis man hier selbst
// umschaltet; ohne Angabe an wie Ft8Applet.
let ft8WfWahl = (() => { try { const v = localStorage.getItem('handfunke.ft8Wf'); return v === null ? null : v !== '0'; } catch (e) { return null; } })();
const ft8WfIstAn = () => ft8WfWahl !== null ? ft8WfWahl : (link.st.ft8WfMac !== null && link.st.ft8WfMac !== undefined ? link.st.ft8WfMac : true);
const ft8Wf = { sammler: new Float32Array(F8WF_N), gefuellt: 0, rate: 12000, zuletzt: 0, bild: null, spektrum: null };
const f8wfHann = (() => { const w = new Float32Array(F8WF_N); for (let i = 0; i < F8WF_N; i++) { w[i] = 0.5 * (1 - Math.cos(2 * Math.PI * i / (F8WF_N - 1))); } return w; })();
function f8wfFft(re, im) {
  const n = re.length;
  for (let i = 1, j = 0; i < n; i++) {
    let bit = n >> 1;
    for (; j & bit; bit >>= 1) { j ^= bit; }
    j ^= bit;
    if (i < j) { [re[i], re[j]] = [re[j], re[i]]; [im[i], im[j]] = [im[j], im[i]]; }
  }
  for (let len = 2; len <= n; len <<= 1) {
    const a = -2 * Math.PI / len, wr = Math.cos(a), wi = Math.sin(a);
    for (let i = 0; i < n; i += len) {
      let cr = 1, ci = 0;
      for (let k = 0; k < len / 2; k++) {
        const ur = re[i + k], ui = im[i + k];
        const vr = re[i + k + len / 2] * cr - im[i + k + len / 2] * ci;
        const vi = re[i + k + len / 2] * ci + im[i + k + len / 2] * cr;
        re[i + k] = ur + vr; im[i + k] = ui + vi;
        re[i + k + len / 2] = ur - vr; im[i + k + len / 2] = ui - vi;
        const t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t;
      }
    }
  }
}
function ft8WfSpeisen(vals, rate, kanaele) {
  const cv = $('ft8Wf');
  if (!cv || cv.hidden || !vals) { return; }
  ft8Wf.rate = rate;
  const k = Math.max(1, kanaele | 0), n = Math.floor(vals.length / k);
  const s = ft8Wf.sammler;
  if (n >= F8WF_N) { for (let i = 0; i < F8WF_N; i++) { s[i] = vals[(n - F8WF_N + i) * k]; } }
  else { s.copyWithin(0, n); for (let i = 0; i < n; i++) { s[F8WF_N - n + i] = vals[i * k]; } }
  ft8Wf.gefuellt = Math.min(F8WF_N, ft8Wf.gefuellt + n);
  const jetzt = performance.now();
  if (ft8Wf.gefuellt < F8WF_N || jetzt - ft8Wf.zuletzt < 60) { return; }
  ft8Wf.zuletzt = jetzt;
  ft8WfRechnen(cv);
}
function ft8WfRechnen(cv) {
  const breite = Math.max(1, Math.round(cv.clientWidth * (window.devicePixelRatio || 1)));
  const re = new Float32Array(F8WF_N), im = new Float32Array(F8WF_N);
  for (let i = 0; i < F8WF_N; i++) { re[i] = ft8Wf.sammler[i] * f8wfHann[i]; }
  f8wfFft(re, im);
  const hzJeBin = ft8Wf.rate / F8WF_N, roh = new Float64Array(breite);
  for (let x = 0; x < breite; x++) {
    const von = Math.max(0, Math.floor((F8WF_MAX_HZ * x / breite) / hzJeBin));
    const bis = Math.min(F8WF_N / 2, Math.floor((F8WF_MAX_HZ * (x + 1) / breite) / hzJeBin) + 1);
    let spitze = 0;
    for (let b = von; b < bis; b++) { spitze = Math.max(spitze, re[b] * re[b] + im[b] * im[b]); }
    roh[x] = 10 * Math.log10(spitze + 1e-12);
  }
  const sortiert = Float64Array.from(roh).sort();
  const boden = sortiert[Math.floor(sortiert.length / 5)];
  const sp = new Float32Array(breite);
  for (let x = 0; x < breite; x++) { sp[x] = Math.min(1, Math.max(0, (roh[x] - boden) / 45)); }
  ft8Wf.spektrum = sp;
  if (!ft8Wf.bild || ft8Wf.bild.width !== breite) {
    ft8Wf.bild = new ImageData(breite, F8WF_ZEILEN);
    const d = ft8Wf.bild.data;
    for (let i = 0; i < d.length; i += 4) { d[i] = 5; d[i + 1] = 5; d[i + 2] = 7; d[i + 3] = 255; }
  }
  const d = ft8Wf.bild.data;
  d.copyWithin(breite * 4, 0, breite * 4 * (F8WF_ZEILEN - 1));
  for (let x = 0; x < breite; x++) {
    const v = sp[x], o = x * 4;
    d[o] = Math.round(255 * Math.min(1, v * 1.6)); d[o + 1] = Math.round(170 * Math.min(1, v * 1.2));
    d[o + 2] = Math.round(70 * v); d[o + 3] = 255;
  }
  ft8WfZeichnen(cv);
}
function ft8WfZeichnen(cv) {
  const dpr = window.devicePixelRatio || 1;
  const b = Math.max(1, Math.round(cv.clientWidth * dpr)), h = Math.max(1, Math.round(cv.clientHeight * dpr));
  if (cv.width !== b || cv.height !== h) { cv.width = b; cv.height = h; }
  const g = cv.getContext('2d');
  g.fillStyle = '#050507'; g.fillRect(0, 0, b, h);
  const sh = Math.max(20 * dpr, Math.floor(h / 3));
  if (ft8Wf.bild && ft8Wf.bild.width === b) {
    const tmp = ft8WfZeichnen.tmp || (ft8WfZeichnen.tmp = document.createElement('canvas'));
    tmp.width = b; tmp.height = F8WF_ZEILEN;
    tmp.getContext('2d').putImageData(ft8Wf.bild, 0, 0);
    g.imageSmoothingEnabled = false;
    g.drawImage(tmp, 0, sh, b, h - sh);
  }
  if (ft8Wf.spektrum) {
    g.strokeStyle = '#d8a55f'; g.lineWidth = 1; g.beginPath();
    const sp = ft8Wf.spektrum, bis = Math.min(b, sp.length);
    for (let x = 0; x < bis; x++) { g.moveTo(x + 0.5, sh); g.lineTo(x + 0.5, sh - sp[x] * sh); }
    g.stroke();
  }
  let ton = null;
  for (const z of alleSpots()) { if (z && z.sendeTon !== null && z.sendeTon !== undefined) { ton = z.sendeTon; break; } }
  ton = ton ?? 1500;
  const tx = Math.min(1, Math.max(0, ton / F8WF_MAX_HZ)) * b;
  g.strokeStyle = '#6fa384'; g.beginPath(); g.moveTo(tx + 0.5, 0); g.lineTo(tx + 0.5, h); g.stroke();
  g.fillStyle = '#6fa384'; g.font = `${10 * dpr}px Menlo, ui-monospace, monospace`;
  g.fillText(String(ton), Math.min(b - 44 * dpr, tx + 3 * dpr), 11 * dpr);
  g.strokeStyle = '#909096'; g.beginPath();
  for (let hz = 500; hz < F8WF_MAX_HZ; hz += 500) { const gx = hz / F8WF_MAX_HZ * b + 0.5; g.moveTo(gx, h - 4 * dpr); g.lineTo(gx, h); }
  g.stroke();
}
function ft8WfStellen() {
  const k = $('ft8WfKnopf'), cv = $('ft8Wf');
  const an = ft8WfIstAn();
  if (k) { k.classList.toggle('on', an); }
  if (cv) {
    const soll = !(istNb() && an);
    if (cv.hidden !== soll) { cv.hidden = soll; if (!soll) { ft8WfZeichnen(cv); } }
  }
}
$('ft8WfKnopf').addEventListener('click', (e) => {
  e.stopPropagation();
  ft8WfWahl = !ft8WfIstAn();
  try { localStorage.setItem('handfunke.ft8Wf', ft8WfWahl ? '1' : '0'); } catch (err) { /* privat */ }
  ft8WfStellen();
});
setInterval(ft8WfStellen, 1000);
ft8WfStellen();
document.querySelectorAll('#ft8Proto [data-proto]').forEach((b) => b.addEventListener('click', (e) => {
  e.stopPropagation(); digiDruecken(b.dataset.proto); setTimeout(zeichneFt8, 300);
}));
// Alle 2 s nachfragen, solange das Panel am Notebook steht.
setInterval(() => {
  if (link.ready && istNb() && !$('ft8Feld').hidden) { link.send('ft8_status:;'); }
}, 2000);
// Der Vorrat kommt als Schwall (bis 400 Zeilen): einmal zeichnen, nicht 400-mal.
let ft8FundWartet = null;
link.addEventListener('ft8fund', () => {
  if (ft8FundWartet === null) { ft8FundWartet = setTimeout(() => { ft8FundWartet = null; zeichneFt8(); }, 60); }
});
setInterval(zeichneFt8, 1000);

// ── QSO eintragen (Entwurf A, Betreiber 2026-10-04) ───────────────────────
//
// Das Blatt schickt NUR Rufzeichen und RST. Frequenz, Betriebsart und Zeit
// setzt Longpath selbst beim Eintragen (TciServer `log_qso:`), und das ist
// Absicht: schickte die Seite sie mit, koennte sie etwas anderes eintragen,
// als das Geraet gerade macht. Die drei Zeilen im Blatt zeigen darum, was
// Longpath nehmen WIRD — sie sind Auskunft, keine Eingabe, und stehen
// deshalb in Messing.
//
// Die Uhr laeuft, solange das Blatt offen ist. Ein Blatt, das die Zeit von
// seinem Oeffnen zeigt, waehrend der Kontakt eine Minute spaeter eingetragen
// wird, behauptet etwas Falsches — dieselbe Regel wie beim S-Meter.
let qsoUhr = null;

/** 14074000 Hz -> "14.074,00 kHz" — Punkt als Tausender, Komma als Dezimal. */
function khzText(hz) {
  const khz = hz / 1000;
  const ganz = Math.floor(khz);
  const rest = Math.round((khz - ganz) * 100);
  const mitPunkt = String(ganz).replace(/\B(?=(\d{3})+(?!\d))/g, '.');
  return `${mitPunkt},${String(rest).padStart(2, '0')} kHz`;
}

function qsoAutomatikZeigen() {
  const v = link.st.vfo[state.trx] ? link.st.vfo[state.trx][0] : null;
  const m = (link.st.mode[state.trx] || '').toUpperCase();
  // Von Hand gesetzt statt toLocaleString: das liefert je nach Browser ein
  // schmales geschuetztes Leerzeichen als Tausendertrennung, und eine
  // Frequenz mit Leerzeichen liest sich am Funkgeraet falsch. Punkt und
  // Komma wie ueberall sonst in dieser Seite.
  $('qsoFreq').textContent = v ? khzText(v) : '—';
  // ADIF kennt LSB/USB nicht als Betriebsart, sondern als Unterart von SSB.
  // Die Seite zeigt trotzdem, was am Geraet steht — umgerechnet wird erst
  // in Longpath, an einer Stelle.
  $('qsoMode').textContent = m || '—';
  const d = new Date();
  const zz = (n) => String(n).padStart(2, '0');
  $('qsoZeit').textContent =
    `${zz(d.getUTCDate())}.${zz(d.getUTCMonth() + 1)}.${d.getUTCFullYear()}  `
    + `${zz(d.getUTCHours())}:${zz(d.getUTCMinutes())}`;
}

// ── Ins Logbuch sehen (2026-10-04) ────────────────────────────────────────
//
// Zwei Fragen, zwei Befehle: `log_last:` fuer die letzten Kontakte,
// `log_dup:` fuer "hatte ich den schon?". Gesammelt und gedeutet wird in
// logbuch.js — hier steht nur, wann gefragt wird und wo es landet.
//
// WARUM ENTPRELLT: `log_dup:` laeuft in Longpath ueber die ganze Datei
// (gemessen 3,8 ms bei 6,6 MB). Je Tastendruck waere das ein Durchlauf fuer
// jeden Zwischenstand eines Rufzeichens — acht Durchlaeufe fuer OE5SOS, und
// sieben Antworten, die niemand lesen will. 350 ms nach dem letzten Tipper
// reicht; wer fertig getippt hat, wartet keine halbe Sekunde.
const sammler = new Sammelstelle();
let dupeFrist = null;
let dupeOffen = '';      // welches Rufzeichen gerade gefragt ist

function logListeZeigen(liste) {
  const el = $('logListe');
  el.textContent = '';
  if (!liste || !liste.length) {
    const d = document.createElement('div');
    d.className = 'leer';
    d.textContent = '—';
    el.appendChild(d);
    return;
  }
  for (const z of liste) {
    const r = document.createElement('div');
    r.className = 'r';
    const w = document.createElement('span');
    w.className = 'wann';
    w.textContent = zeitKurz(z.datum, z.zeit) || '—';
    const ruf = document.createElement('span');
    ruf.className = 'ruf';
    ruf.textContent = z.ruf;
    const wo = document.createElement('span');
    wo.className = 'wo';
    wo.textContent = [z.band, z.mode].filter(Boolean).join(' ');
    r.append(w, ruf, wo);
    // Fuer die Tabelle am Notebook (RotorLogbookPanel m_recent: UTC, Freq,
    // Call, Band, Mode). Freq mit drei Stellen, unbekannt ein Strich; Mode
    // ist der Submode, wenn es einen gibt (FT4 statt MFSK).
    r.dataset.utc = /^\d{4,6}$/.test(z.zeit || '') ? z.zeit.slice(0, 2) + ':' + z.zeit.slice(2, 4) : '';
    r.dataset.freq = z.mhz ? z.mhz.toFixed(3) : '';
    r.dataset.ruf = z.ruf || '';
    r.dataset.band = z.band || '';
    r.dataset.mode = z.submode || z.mode || '';
    el.appendChild(r);
  }
}

function logListeHolen() {
  if (!link.ready) { return; }
  sammler.beginnen();
  link.send('log_last:12');   // RotorLogbookPanel zeigt 12
}

function dupeZeigen(satz) {
  const el = $('qsoDupe');
  el.textContent = satz.text;
  el.className = `dupe${satz.art ? ' d-' + satz.art : ''}`;
}

let workedIst = null;   // Runde 149: letzte log_worked-Antwort
link.addEventListener('logworked', (e) => {
  const args = (e.detail || {}).args;
  if (!args) { return; }   // altes Longpath: bleibt bei log_dup
  const w = workedZeile(args);
  if (!w || w.ruf !== dupeOffen || !istNb()) { return; }
  workedIst = w;
  dupeZeigen({ text: w.text, art: w.art });
});
window.__flagge = (ruf) => (workedIst && workedIst.ruf === ruf ? workedIst.flagge : '');
let dupeBefund = null;   // Runde 145: letzte log_dup-Antwort, fuer die Rueckfrage
function dupeFragen() {
  const ruf = ($('qsoRuf').value || '').trim().toUpperCase();
  clearTimeout(dupeFrist);
  if (ruf.length < 3) {
    // Unter drei Zeichen ist jedes Rufzeichen noch jedes andere. Eine
    // Auskunft darueber waere beliebig.
    dupeOffen = '';
    dupeZeigen({ text: '', art: '' });
    return;
  }
  dupeFrist = setTimeout(() => {
    if (!link.ready) { return; }
    dupeOffen = ruf;
    link.send(`log_dup:${feld(ruf)}`);
    // Runde 149: im Notebook die worked-Zeile von Longpath selbst.
    if (istNb()) { link.send(`log_worked:${feld(ruf)}`); }
  }, 350);
}

link.addEventListener('logzeile', (e) => {
  sammler.zeile(zeileLesen((e.detail || {}).args || []));
});

link.addEventListener('logende', (e) => {
  const d = e.detail || {};
  if (d.anzahl === null || d.anzahl === undefined) {
    // Abgelehnt (z. B. Logbuch aus dem Netz abgeschaltet). Die Liste bleibt
    // leer und sagt, warum — statt still leer zu bleiben und wie ein leeres
    // Logbuch zu wirken.
    sammler.abschluss(-1);
    const el = $('logListe');
    el.textContent = '';
    const x = document.createElement('div');
    x.className = 'leer';
    x.textContent = d.text || 'nicht freigegeben';
    el.appendChild(x);
    return;
  }
  const liste = sammler.abschluss(d.anzahl);
  // null heisst: es fehlen Zeilen. Dann NICHT zeigen — eine kuerzere Liste
  // sieht aus wie ein kuerzeres Logbuch.
  if (liste) { logListeZeigen(liste); }
});

link.addEventListener('logdupe', (e) => {
  const d = e.detail || {};
  if (!d.args) { dupeZeigen({ text: d.text || '', art: '' }); return; }
  const b = befundLesen(d.args);
  // Eine Antwort auf ein Rufzeichen, das inzwischen weitergetippt wurde,
  // gehoert nicht mehr unter das Feld.
  if (!b || b.ruf !== dupeOffen) { return; }
  dupeBefund = b;
  // Notebook: der Wortlaut des Mac-Panels; am Telefon der deutsche Satz.
  // Hat Longpath die worked-Zeile schon geliefert, gilt die (sie kennt
  // NEW DXCC und neue Baender); log_dup ist dann nur fuer die Rueckfrage.
  if (istNb() && workedIst && workedIst.ruf === b.ruf) { return; }
  dupeZeigen(istNb() ? workedSatz(b) : dupeSatz(b));
});

function qsoOeffnen() {
  $('qsoRuf').value = '';
  $('qsoMeldung').textContent = '';
  $('qsoMeldung').className = '';
  $('qsoOk').disabled = false;
  dupeZeigen({ text: '', art: '' });
  dupeOffen = '';
  logListeHolen();
  qsoAutomatikZeigen();
  clearInterval(qsoUhr);
  qsoUhr = setInterval(qsoAutomatikZeigen, 5000);
  $('qsoBlatt').classList.add('an');
  // Erst nach dem Einblenden, sonst bleibt die Tastatur auf iOS zu.
  setTimeout(() => $('qsoRuf').focus(), 50);
}

function qsoSchliessen() {
  clearInterval(qsoUhr); qsoUhr = null;
  $('qsoBlatt').classList.remove('an');
  $('qsoRuf').blur();
}

function qsoEintragen() {
  const ruf = ($('qsoRuf').value || '').trim().toUpperCase();
  if (!ruf) { $('qsoRuf').focus(); return; }
  if (!link.ready) {
    // Nicht senden und so tun als ob: ohne stehende Verbindung kommt der
    // Kontakt nirgends an, und das Blatt sagt es.
    $('qsoMeldung').textContent = 'keine Verbindung — nicht eingetragen';
    $('qsoMeldung').className = 'warn';
    return;
  }
  // Runde 145: im Notebook wie RotorLogbookPanel::logContact -- fragen,
  // nicht ablehnen. Grundlage ist dieselbe Regel (log_dup: <dupe>), die
  // Longpath fuer den Eintrag benutzt.
  // Die Regel ist AdifLog::isSameQso: dasselbe Band und dieselbe Betriebsart
  // UND hoechstens kDuplicateToleranceMinutes = 2 Minuten auseinander.
  // `dupe` in log_dup_ok heisst nur "schon auf Band und Mode" -- erst mit
  // der Zeit des juengsten Kontakts wird daraus ein Doppel.
  const bndHier = bandFuer(((link.st.vfo || [])[state.trx] || [])[0] || 0).replace(' ', '');
  const vorMin = (() => {
    const d = dupeBefund;
    if (!d || !/^\d{8}$/.test(d.datum) || !/^\d{6}$/.test(d.zeit)) { return Infinity; }
    const t = Date.UTC(+d.datum.slice(0, 4), +d.datum.slice(4, 6) - 1, +d.datum.slice(6, 8),
      +d.zeit.slice(0, 2), +d.zeit.slice(2, 4), +d.zeit.slice(4, 6));
    return Math.abs(Date.now() - t) / 60000;
  })();
  if (istNb() && dupeBefund && dupeBefund.ruf === ruf && dupeBefund.dupe && vorMin <= 2
      && (!bndHier || !dupeBefund.band || dupeBefund.band.toLowerCase() === bndHier.toLowerCase())) {
    const bnd = bndHier || 'this band';
    if (!window.confirm(`You already have ${ruf} on ${bnd} at about this time.\n\nLog it again?`)) {
      $('qsoMeldung').textContent = `Not logged — ${ruf} is already in the log`;
      $('qsoMeldung').className = 'warn';
      return;
    }
  }
  const rs = ($('qsoRstS').value || '59').trim() || '59';
  const re = ($('qsoRstE').value || '59').trim() || '59';
  $('qsoOk').disabled = true;
  $('qsoMeldung').textContent = 'wird eingetragen…';
  $('qsoMeldung').className = '';
  // Durch feld(): ein Semikolon im Rufzeichen macht aus dem Eintrag
  // einen zweiten Befehl -- und der naechste in der Zeile waere der
  // Sendebefehl. Begruendung bei feld() in tci.js.
  // Der Kommentar wie „comment“ im RotorLogbookPanel (2026-12-05): ein
  // Komma darf bleiben -- Longpath nimmt alles nach dem dritten Komma als
  // EINEN Text. Das Semikolon und Steuerzeichen nicht (siehe feld()).
  const km = ($('qsoKommentar') ? $('qsoKommentar').value : '')
    .replace(/[;\r\n\t\x00-\x1f]/g, ' ').replace(/\s+/g, ' ').trim().slice(0, 200);
  link.send(`log_qso:${feld(ruf)},${feld(rs)},${feld(re)}${km ? ',' + km : ''}`);
  // Kommt keine Antwort, bleibt es nicht bei "wird eingetragen" stehen.
  // Eine Anzeige, die ewig auf dem Zwischenstand verharrt, liest sich wie
  // ein Erfolg.
  clearTimeout(qsoEintragen._frist);
  qsoEintragen._frist = setTimeout(() => {
    if (!$('qsoOk').disabled) { return; }
    $('qsoOk').disabled = false;
    $('qsoMeldung').textContent = 'keine Antwort — nicht sicher eingetragen';
    $('qsoMeldung').className = 'warn';
  }, 4000);
}

link.addEventListener('qso', (e) => {
  clearTimeout(qsoEintragen._frist);
  const d = e.detail || {};
  $('qsoOk').disabled = false;
  if (d.ok) {
    // Runde 144: im Notebook wie RotorLogbookPanel::logContact
    // ("Logged %1" + " on %2"), am Telefon bleibt der deutsche Satz.
    const bnd = bandFuer(((link.st.vfo || [])[state.trx] || [])[0] || 0).replace(' ', '');
    $('qsoMeldung').textContent = istNb() ? `Logged ${d.text}${bnd ? ' on ' + bnd : ''}` : `${d.text} eingetragen`;
    $('qsoMeldung').className = 'ok';
    $('qsoRuf').value = '';
    if ($('qsoKommentar')) { $('qsoKommentar').value = ''; }
    dupeZeigen({ text: '', art: '' });
    dupeOffen = '';
    // Runde 144: wie am Mac leert das Loggen auch Stationszeile und Raster.
    rotorRufGefragt = ''; rotorPeilZeichnen();
    // Der Beleg: der eigene Kontakt steht jetzt als erste Zeile in der
    // Liste. Die Erfolgsmeldung kann das nur behaupten.
    logListeHolen();
    // Offen lassen: im Pile-up kommt der naechste sofort, und ein Blatt,
    // das nach jedem Kontakt zugeht, kostet zwei Tipper je QSO.
    setTimeout(() => $('qsoRuf').focus(), 30);
  } else {
    $('qsoMeldung').textContent = d.text || 'abgelehnt';
    $('qsoMeldung').className = 'warn';
  }
});

$('logAuf').addEventListener('click', qsoOeffnen);
$('qsoAb').addEventListener('click', qsoSchliessen);
$('qsoOk').addEventListener('click', qsoEintragen);
$('qsoRuf').addEventListener('keydown', (e) => {
  if (e.key === 'Enter') { e.preventDefault(); qsoEintragen(); }
});
$('qsoRuf').addEventListener('input', dupeFragen);
$('logFrisch').addEventListener('click', logListeHolen);
// Tippen auf den Grund schliesst, wie beim Frequenz-Blatt.
$('qsoBlatt').addEventListener('click', (e) => {
  if (e.target === $('qsoBlatt')) { qsoSchliessen(); }
});

function qsyOeffnen() {
  const v = link.st.vfo[state.trx] ? link.st.vfo[state.trx][0] : null;
  $('qsyFeld').value = v ? (v / 1e6).toFixed(5) : '';
  $('qsy').classList.add('an');
  // Erst nach dem Einblenden, sonst bleibt die Tastatur auf iOS zu.
  setTimeout(() => { $('qsyFeld').focus(); $('qsyFeld').select(); }, 50);
}
function qsySchliessen() { $('qsy').classList.remove('an'); $('qsyFeld').blur(); }
function qsySetzen() {
  const hz = hzAusEingabe($('qsyFeld').value);
  if (hz === null) { $('qsyFeld').value = ''; return; }
  if (!vfoSenden(hz)) { qsySchliessen(); return; }
  // Wie beim Bandwechsel: ein Schnitt sagt, ab wo der neue Massstab gilt.
  wasserfallSchnitt(); letzteMitteHz = hz;
  qsySchliessen();
}
$('hz').addEventListener('click', qsyOeffnen);
$('qsyOk').addEventListener('click', qsySetzen);
$('qsyAb').addEventListener('click', qsySchliessen);
$('qsyFeld').addEventListener('keydown', (e) => { if (e.key === 'Enter') qsySetzen(); });
$('qsy').addEventListener('click', (e) => { if (e.target === $('qsy')) qsySchliessen(); });

// ── Tippen springt dorthin (2026-10-01) ─────────────────────────────────────
//
// Betreiber: "wenn ich ein signal sehe, vor allem im unteren pandapter
// möchte ich auch dort hinklicken, das funktioniert aber nicht".
//
// Es ging nicht, weil die Totzone (gegen ungewolltes Verstimmen beim
// Anfassen) jeden Tipp verschluckte, ohne ihn je als Befehl zu werten. Das
// war eine halbe Loesung: nicht verstimmen ist richtig, nichts tun ist es
// nicht.
//
// Jetzt: ein kurzer Tipp OHNE Bewegung springt auf die getippte Stelle, ein
// Wisch zieht wie bisher. Beide Canvas liegen im selben Element, also gilt
// das fuer Spektrum und Wasserfall gleichermassen — und gerade im
// Wasserfall sieht man eine Station oft zuerst.
// Das Menue der Spot-Gruppe, nach SpectrumWidget::showSpotClusterPopup:
// je Spot "RUF  kHz  Mode", ein Tipp stimmt auf die Frequenz ab.
function spotGruppeZeigen(spots, cx, cy) {
  spotGruppeSchliessen();
  const m = document.createElement('div');
  m.id = 'spotGruppe';
  for (const s of spots) {
    const b = document.createElement('button');
    b.type = 'button';
    b.textContent = `${s.ruf.padEnd(10, '\u00a0')}  ${(s.hz / 1000).toFixed(1)} kHz${s.mode ? '  ' + s.mode : ''}`;
    b.addEventListener('click', () => { spotGruppeSchliessen(); vfoSenden(s.hz); spotsBaldHolen(); });
    m.appendChild(b);
  }
  document.body.appendChild(m);
  const r = m.getBoundingClientRect();
  m.style.left = Math.max(4, Math.min(cx, innerWidth - r.width - 4)) + 'px';
  m.style.top = Math.max(4, Math.min(cy, innerHeight - r.height - 4)) + 'px';
  setTimeout(() => document.addEventListener('pointerdown', spotGruppeAussen, true), 0);
}
// Rechtsklick auf ein Rufzeichen (Notebook), nach dem Spot-Menue in
// SpectrumWidget::mousePressEvent: Tune to, Turn rotor to, Copy Callsign,
// Lookup on QRZ. „Remove Spot" fehlt: spot_delete ist in TciProtocol nur
// ein Platzhalter. „Turn rotor" waehlt das Ziel vor und zeigt Rotor / Log;
// gedreht wird wie sonst in der App erst mit dem Drehknopf.
// Aus der Spot List (SpotHubDialog, Kontextmenue der Tabelle) kommt statt
// QRZ/Kopieren „Take Spot: RUF" -- Rufzeichen in Rotor / Log, nichts wird
// eingetragen (takeSpot: ein Spot ist kein Kontakt).
let spotKlick = null;   // letzter Klick auf ein Rufzeichen (Notebook)
function rotorLogMit(ruf) {
  const reiter = document.querySelector('.dtReiter[data-reiter="rl"]');
  if (reiter && !reiter.classList.contains('an')) { reiter.click(); }
  const feld = $('qsoRuf');
  if (istNb() && feld) { feld.value = ruf; feld.dispatchEvent(new Event('input', { bubbles: true })); }
  if (rotorFeldAn) { rotorPeilen(ruf); }
}
function spotMenueZeigen(m0, cx, cy, ausListe = false) {
  spotGruppeSchliessen();
  const m = document.createElement('div');
  m.id = 'spotGruppe';
  m.className = 'spotMenue';   // Systemschrift wie QMenu, nicht Mono
  const punkt = (text, tun) => {
    const b = document.createElement('button');
    b.type = 'button';
    b.textContent = text;
    b.addEventListener('click', () => { spotGruppeSchliessen(); tun(); });
    m.appendChild(b);
  };
  punkt(`Tune to ${m0.ruf}`, () => { vfoSenden(m0.hz); spotsBaldHolen(); });
  if (rotorFeldAn) { punkt(`Turn rotor to ${m0.ruf}\u2026`, () => rotorLogMit(m0.ruf)); }
  if (ausListe) {
    punkt(`Take Spot: ${m0.ruf}`, () => rotorLogMit(m0.ruf));
  } else {
    punkt('Copy Callsign', () => { try { navigator.clipboard.writeText(m0.ruf); } catch (e) {} });
    punkt('Lookup on QRZ', () => qrzOeffnen(m0.ruf));
  }
  document.body.appendChild(m);
  const r = m.getBoundingClientRect();
  m.style.left = Math.max(4, Math.min(cx, innerWidth - r.width - 4)) + 'px';
  m.style.top = Math.max(4, Math.min(cy, innerHeight - r.height - 4)) + 'px';
  setTimeout(() => document.addEventListener('pointerdown', spotGruppeAussen, true), 0);
}
// Tooltip ueber einem Rufzeichen bzw. einem „+N" (Notebook), wie
// SpectrumWidget::mouseMoveEvent: „RUF  14.0740 MHz", Mode, Source,
// Spotted (UTC); Spotter und Kommentar liefert spot_zeile nicht. Stil wie
// QToolTip im AppTheme (kButtonBg, Rand kBorder, Polster 3, Ecken 6).
let spotTipEl = null;
function spotTipWeg() { if (spotTipEl) { spotTipEl.remove(); spotTipEl = null; } spotHoverMelden(null); }
// Runde 63: Hover in beide Richtungen wie am Mac -- SpectrumWidget meldet
// spotHoverIndexChanged, SpotHubDialog waehlt die Zeile
// (setHoveredPanadapterSpot); umgekehrt meldet die Spot List ihre Zeile
// (spotListHoverChanged), und das Bild zieht einen gelben Rahmen um das
// Rufzeichen (m_hoverSpotIndexExternal: 2 px, #ffff00 Deckung 220, Ecken 4,
// 2 px um den Kasten). Ueber DOM-Ereignisse, desktop.js haengt sich an.
let spotHoverZuletzt = '', spotListeHover = '';
function spotHoverMelden(m) {
  const k = m ? m.ruf + '@' + m.hz : '';
  if (k === spotHoverZuletzt) { return; }
  spotHoverZuletzt = k;
  document.dispatchEvent(new CustomEvent('lp-spot-hover', { detail: m ? { ruf: m.ruf, hz: m.hz } : null }));
}
document.addEventListener('lp-spotliste-hover', (e) => {
  const d = e.detail;
  spotListeHover = d ? d.ruf + '@' + d.hz : '';
});
$('scope').addEventListener('pointermove', (e) => {
  if (!istNb() || e.pointerType !== 'mouse' || e.buttons) { spotTipWeg(); return; }
  const r = $('scope').getBoundingClientRect(), rp = pan.getBoundingClientRect();
  if (!r.width || !rp.height) { spotTipWeg(); return; }
  const x = (e.clientX - r.left) / r.width * panBreite, y = (e.clientY - rp.top) / rp.height * panHoehe;
  const m0 = trefferAufSchrift(spotMarken, x, y, 0);
  const g = m0 ? null : spotGruppen.find((q) => x >= q.kasten.x && x <= q.kasten.x + q.kasten.b
    && y >= q.kasten.y && y <= q.kasten.y + q.kasten.h);
  if (m0 || g) { pan.style.cursor = 'pointer'; }   // ueber einer Marke die Hand
  if (!m0 && !g) { spotTipWeg(); return; }
  spotHoverMelden(m0 || null);
  const esc = (t) => String(t).replace(/[&<>]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;' }[c]));
  let html;
  if (m0) {
    html = `<b>${esc(m0.ruf)}</b>&nbsp;&nbsp;${(m0.hz / 1e6).toFixed(4)} MHz`;
    if (m0.mode) { html += `<br>Mode: ${esc(m0.mode)}`; }
    if (m0.quelle) { html += `<br>Source: ${esc(m0.quelle)}`; }
    // Spotter und Kommentar wie spotTooltip (spot_zeile Felder 9/10).
    if (m0.spotter) { html += `<br>Spotter: ${esc(m0.spotter)}`; }
    if (m0.kommentar) { html += `<br>${esc(m0.kommentar)}`; }
    const nach = ft8Abruf ? (performance.now() - ft8Abruf) / 1000 : 0;
    const d = new Date(Date.now() - ((m0.alterSek || 0) + nach) * 1000);
    html += `<br>Spotted: ${d.toISOString().slice(0, 19).replace('T', ' ')} UTC`;
  } else {
    const n = g.spots.length;
    html = `<b>${n} spot${n === 1 ? '' : 's'} at this freq</b>`;
    g.spots.slice(0, 8).forEach((sp) => { html += `<br>${esc(sp.ruf)} ${(sp.hz / 1e6).toFixed(4)} ${esc(sp.mode || '')}`; });
    if (n > 8) { html += `<br>... ${n - 8} more`; }
  }
  if (!spotTipEl) { spotTipEl = document.createElement('div'); spotTipEl.className = 'lpTip'; document.body.appendChild(spotTipEl); }
  if (spotTipEl.innerHTML !== html) { spotTipEl.innerHTML = html; }
  const b = spotTipEl.getBoundingClientRect();
  spotTipEl.style.left = Math.min(e.clientX + 12, innerWidth - b.width - 4) + 'px';
  spotTipEl.style.top = Math.min(e.clientY + 18, innerHeight - b.height - 4) + 'px';
}, { passive: true });
$('scope').addEventListener('pointerleave', spotTipWeg);
$('scope').addEventListener('pointerdown', spotTipWeg);
$('scope').addEventListener('contextmenu', (e) => {
  if (!istNb()) { return; }
  const r = $('scope').getBoundingClientRect(), rp = pan.getBoundingClientRect();
  if (!r.width || !rp.height) { return; }
  const m0 = trefferAufSchrift(spotMarken,
    (e.clientX - r.left) / r.width * panBreite, (e.clientY - rp.top) / rp.height * panHoehe);
  if (!m0) { return; }
  e.preventDefault();
  spotMenueZeigen(m0, e.clientX, e.clientY);
});
function spotGruppeAussen(e) {
  const m = $('spotGruppe');
  if (m && !m.contains(e.target)) { spotGruppeSchliessen(); }
}
function spotGruppeSchliessen() {
  const m = $('spotGruppe');
  if (m) { m.remove(); }
  document.removeEventListener('pointerdown', spotGruppeAussen, true);
}

function frequenzAnStelle(clientX) {
  const r = $('scope').getBoundingClientRect();
  if (!r.width) { return null; }
  const spanne = bildSpanneHz(192000);
  const mitte  = bildMitteHz();
  if (!mitte) { return null; }
  // Die Bildmitte: dds:, sonst die Abstimmfrequenz (Runde 55).
  // Runde 54: auf die Achse bezogen; im Streifen rechts wird nicht abgestimmt.
  const wA = r.width * achseAnteil();
  if (clientX - r.left > wA) { return null; }
  const versatz = (clientX - r.left) / wA - 0.5;
  // Runde 57: am Notebook auf den Abstimmschritt wie am Mac (m_stepHz in
  // mouseReleaseEvent/mouseMoveEvent), am Telefon nach der Spanne.
  const raster = istNb() ? (kFeinHz || 100) : spanne <= 24000 ? 10 : (spanne <= 96000 ? 50 : 100);
  return Math.round((mitte + versatz * spanne) / raster) * raster;
}

$('scope').addEventListener('pointerup', (e) => {
  // Kein Wisch gewesen und nur ein Finger im Spiel? Dann war es ein Tipp.
  if (!wischAktiv && zeiger.size <= 1 && wischVon !== null) {
    // Zuerst die Spots: liegt eine Marke unter dem Finger, gilt IHRE
    // Frequenz und nicht die getippte Stelle. Sonst landet man je nach
    // Fingerbreite ein paar hundert Hertz daneben -- genau das, was der
    // Spot verhindern soll. Gerechnet wird in Canvas-Einheiten, weil
    // `spotMarken` beim Zeichnen so entstanden ist.
    const r = $('scope').getBoundingClientRect();
    const xCanvas = r.width
      ? (e.clientX - r.left) / r.width * panBreite : -1;
    // Der Panadapter ist nur der OBERE Teil des Feldes; darunter liegt der
    // Wasserfall. Die y-Umrechnung muss darum auf die Hoehe des Canvas
    // gehen und nicht auf die des ganzen Feldes.
    const rPan2 = pan.getBoundingClientRect();
    const yCanvas = rPan2.height
      ? (e.clientY - rPan2.top) / rPan2.height * panHoehe : -1;

    // ── Auf der SCHRIFT: das Rufzeichen ist gemeint, nicht die Frequenz ──
    //
    // Ein Tipp schlaegt es bei QRZ nach, zwei tragen es ins QSO-Blatt. Der
    // einzelne Tipp muss darum kurz warten, ob ein zweiter kommt -- anders
    // ist beides auf einem Telefon nicht zu unterscheiden. 280 ms ist das
    // uebliche Mass; darunter trennt es Doppeltipps von zittrigen Fingern
    // nicht mehr.
    // Ein "+N"-Abzeichen klappt wie am Mac (showSpotClusterPopup) die
    // Liste der Spots auf, die keinen Platz mehr fanden.
    // Zweiter Klick kurz nach einem auf ein Rufzeichen und an derselben
    // Stelle: der Doppelklick. Gemerkt statt neu getroffen -- der erste
    // Klick hat abgestimmt, das Bild ist schon gewandert (wie
    // m_spotKlickRufzeichen am Mac: Intervall + 200 ms, 4 px).
    if (istNb() && spotKlick && performance.now() - spotKlick.wann <= 700
        && Math.abs(e.clientX - spotKlick.x) + Math.abs(e.clientY - spotKlick.y) <= 4) {
      const k = spotKlick; spotKlick = null; wischVon = null;
      vfoSenden(k.hz);
      rotorLogMit(k.ruf);
      return;
    }
    const gruppe = (r.width && rPan2.height)
      ? spotGruppen.find((g) => xCanvas >= g.kasten.x - 4 && xCanvas <= g.kasten.x + g.kasten.b + 4
        && yCanvas >= g.kasten.y - 4 && yCanvas <= g.kasten.y + g.kasten.h + 4) : null;
    if (gruppe) {
      wischVon = null;
      spotGruppeZeigen(gruppe.spots, e.clientX, e.clientY);
      return;
    }
    const schrift = (r.width && rPan2.height)
      ? trefferAufSchrift(spotMarken, xCanvas, yCanvas) : null;
    if (schrift && istNb()) {
      // Am Mac stimmt ein Klick auf das Rufzeichen ab (frequencyClicked +
      // spotTriggered); QRZ, Rotor usw. liegen im Rechtsklick-Menue. Ein
      // Doppelklick stimmt ab UND gibt das Rufzeichen an Rotor / Log
      // (mouseDoubleClickEvent -> spotLogRequested -> takeSpot).
      wischVon = null;
      vfoSenden(schrift.hz);
      spotsBaldHolen();
      spotKlick = { ruf: schrift.ruf, hz: schrift.hz, wann: performance.now(), x: e.clientX, y: e.clientY };
      return;
    }
    if (schrift) {
      wischVon = null;
      const jetzt = performance.now();
      if (spotTipp.ruf === schrift.ruf && (jetzt - spotTipp.wann) < 280) {
        clearTimeout(spotTipp.frist);
        spotTipp.ruf = null;
        qsoOeffnenMit(schrift.ruf);
      } else {
        spotTipp.ruf = schrift.ruf;
        spotTipp.wann = jetzt;
        clearTimeout(spotTipp.frist);
        spotTipp.frist = setTimeout(() => {
          spotTipp.ruf = null;
          // Gibt es einen Rotor, steht das Rufzeichen auch gleich dort,
          // gepeilt -- gedreht wird erst mit KURZ/LANG (2026-11-27).
          if (rotorFeldAn) { rotorPeilen(schrift.ruf); }
          qrzOeffnen(schrift.ruf);
        }, 280);
      }
      return;
    }

    const treffer = r.width ? trefferBei(spotMarken, xCanvas) : null;
    if (treffer) {
      vfoSenden(treffer.hz);
      spotsBaldHolen();
      wischVon = null;
      return;
    }
    const ziel = frequenzAnStelle(e.clientX);
    if (ziel) {
      const vorher = link.st.vfo[state.trx] ? link.st.vfo[state.trx][0] : ziel;
      vfoSenden(ziel);
      // Nicht hier schieben: mitteVerfolgen() tut es, sobald das Geraet die
      // neue Frequenz bestaetigt. Zweimal schieben hiesse doppelt schieben.
    }
  }
  // Den letzten Stand nachreichen: durch die Drosselung kann bis zu ein
  // Intervall Wegstrecke ungesendet geblieben sein, und dann steht das
  // Geraet ein Stueck neben dem, wo der Finger losgelassen hat.
  if (wischAktiv && wischZiel !== null) {
    vfoSenden(wischZiel);
    // Auch hier nicht selbst schieben — siehe mitteVerfolgen().
  }
  wischVon = null; wischAktiv = false; wischZiel = null;
  state.bildHalten = false;
  state.wischVersatzPx = 0; state.wischZielHz = null;
});
// Abbruch raeumt GENAU SO AUF wie ein Loslassen.
//
// Hier fehlten `bildHalten` und `wischVersatzPx`, und das war kein
// Schoenheitsfehler: iOS feuert pointercancel, sobald es die Lupe aufzieht —
// also genau dann, wenn der Finger etwas laenger auf dem Bild liegt. Danach
// blieb `bildHalten` fuer immer wahr, der spectrum-Horcher stieg bei jedem
// Bild sofort wieder aus, der Wasserfall bekam keine Zeile mehr und die
// Fusszeile meldete, es komme kein Bild. Betreiber am 2026-10-02: "zu langes
// bleiben am cursor im panadapter loescht den wasserfall und es steht, kein
// funkgeraet gefunden". Es war nie das Funkgeraet — es war diese Zeile.
$('scope').addEventListener('pointercancel', () => {
  wischVon = null; wischAktiv = false; wischZiel = null;
  state.bildHalten = false; state.wischVersatzPx = 0; state.wischZielHz = null;
  zeiger.clear(); kneifVon = 0;
});

// Fangnetz: liegt kein Finger mehr auf dem Bild, darf nichts mehr eingefroren
// sein. Greift auch, wenn ein Ereignis ganz ausbleibt — und ein eingefrorenes
// Bild ist der eine Zustand, aus dem der Bediener nicht von selbst herausfindet.
setInterval(() => {
  if (state.bildHalten && zeiger.size === 0 && wischVon === null) {
    state.bildHalten = false; state.wischVersatzPx = 0; state.wischZielHz = null;
  }
}, 1000);

// ── Abstimmtraeger: bewusst KEIN Knopf ──────────────────────────────────────
//
// Hier stand bis zum 2026-09-30 ein Klickhorcher, der `tune:N,true` schickte.
// Das war ein Fehler, und zwar ein sendender: der Abstimmtraeger legt einen
// Dauertraeger mit voller Leistung auf die Antenne. Er heisst nur nicht
// „senden", deshalb ist er beim Nachdenken ueber die Sendesperre durchgerutscht
// — waehrend die SENDEN-Taste daneben ausdruecklich tot war.
//
// Dazu kam, was die Durchsicht am selben Tag am Server fand: der tune-Weg war
// der einzige Sendeweg ohne Besitzer, Wachhund und Sendezeit-Deckel (das ist
// jetzt behoben, TciServer.cpp). Ein Telefon, dessen WLAN abreisst oder das
// iOS einfriert, haette den Traeger unbegrenzt stehen lassen.
//
// Die Handfunke ist zum Hoeren und Bedienen. Beide Sendetasten sind tot und
// sehen auch so aus. Soll das Telefon eines Tages senden duerfen, ist das eine
// bewusste Erweiterung mit eigener Zustandsmeldung vom Server und einer
// Sicherung gegen Fehltipp (langes Druecken) — nicht ein Knopf, der still
// funktioniert, weil die Verbindung zufaellig ueber Loopback lief.

// ── Ereignisse vom Draht ────────────────────────────────────────────────────
link.addEventListener('open', () => {
  // Anmelden, falls ein Token hinterlegt ist. Auf Loopback verlangt der Server
  // keines und verwirft die Zeile stillschweigend — schadet also nicht.
  // Aus dem Netz beantwortet er BIS DAHIN nichts, deshalb muss das hier ganz
  // vorne stehen, vor jeder Anforderung.
  if (state.token) { link.send(`auth:${feld(state.token)}`); }

  // ── Tonformat aushandeln, BEVOR der Strom startet ────────────────────────
  //
  // 48 kHz float32 stereo sind 384 kB/s. 12 kHz int16 mono sind 24 — Faktor
  // sechzehn, ohne einen einzigen Codec. Die Bandbreite von 6 kHz reicht für
  // alles, was ein Empfänger an Sprache herausgibt (SSB endet bei 3 kHz), und
  // mono ist richtig, weil hier ohnehin ein Empfänger zu hören ist.
  //
  // Erst danach lohnt Opus — es würde die verbleibenden 24 auf etwa 4 kB/s
  // drücken, kostet aber eine Bibliothek im Browser.
  // ── Messwerte anfordern ──────────────────────────────────────────────────
  //
  // Longpath schickt sie NICHT von selbst: `rxSensorsEnabled` steht ab Werk
  // auf false und wird erst durch diese Zeile wahr (TciClientSession.h:235).
  // Das ist Thetis-getreu — dort verlangt `setRxSensorsEnabled` ebenfalls
  // eine ausdrueckliche Anmeldung. Ohne sie bleibt der Signalbalken leer,
  // und genau das war am echten Geraet zu sehen, bevor diese Zeile stand.
  //
  // 200 ms ist die Server-Vorgabe und zugleich sein unteres Ende der
  // sinnvollen Spanne; schneller braucht ein Balken nicht zu sein, und
  // langsamer wirkt er traege.
  link.send(`rx_sensors_enable:true,200`);
  link.send(`tx_sensors_enable:true,200`);
  // ALC dazu (Longpath-eigen). Ein aelteres Longpath kennt den Befehl nicht
  // und schweigt -- dann bleibt die Zeile bei „—".
  link.send(`tx_alc_enable:true`);

  link.send(`audio_samplerate:${state.audioRate}`);
  link.send(`audio_stream_channels:1`);
  // mu-law: ein Byte je Abtastung statt zwei. Bei 12 kHz mono sind das
  // 13,3 statt 24,9 kB/s — die Haelfte des gesamten Datenverbrauchs, ohne
  // eine fremde Bibliothek auf einer der beiden Seiten. Was man hoert, ist
  // an echtem Kurzwellenton gemessen gleichwertig (37,7 dB Stoerabstand,
  // unter dem Bandrauschen jedes Empfaengers).
  //
  // Ein fremder Server kennt den Namen nicht. Longpath sagt dann im
  // Protokoll Bescheid und bleibt beim bisherigen Format; frueher fiel es
  // still auf float32 — das Achtfache. Unten wird deshalb geprueft, was
  // wirklich gilt.
  link.send(`audio_stream_sample_type:mulaw8`);

  // Nachfassen: bestaetigt der Server nicht mulaw8, auf int16 zurueck. Ohne
  // das haengt der Ton an der Hoffnung, dass die Gegenseite den Namen kennt.
  // Nachfassen: kommen nach drei Sekunden KEINE mu-law-Rahmen an, auf int16
  // zurueck. Geprueft wird am Binaerkopf (audioTypRahmen), nicht am
  // Text-Echo — das kommt aus dem globalen RadioModel und meldet, was
  // irgendwo eingestellt ist, nicht was diese Verbindung bekommt. Am
  // 2026-09-30 live in die Falle getappt: das Echo sagte int16, die Seite
  // schaltete daraufhin selbst zurueck, und der billige Ton kam nie zum
  // Einsatz, obwohl der Server ihn geliefert haette.
  clearTimeout(state.tonTypPruefung);
  state.tonTypPruefung = setTimeout(() => {
    if (link.st.audioTypRahmen !== null && link.st.audioTypRahmen !== 101) {
      link.send(`audio_stream_sample_type:int16`);
    }
  }, 3000);

  link.send(`audio_start:${state.trx}`);

  // Zuerst das FERTIGE Spektrum: die Punktzahl ist unsere Breite, mehr kann
  // der Schirm nicht zeigen. Gegen rohes I/Q spart das den Faktor sechzig.
  // Ein fremder Server (Thetis, ExpertSDR) kennt den Befehl nicht und
  // verwirft ihn antwortlos — deshalb steht darunter der Rückfall.
  link.send(`spectrum_start:${state.trx},${punkte},12,${state.spanneHz}`);

  // Rückfall auf rohes I/Q — aber nur, wenn der Server den Befehl gar nicht
  // KENNT, nicht schon dann, wenn gerade keine Bilder kommen.
  //
  // Bis 2026-09-30 hing der Rückfall am Ausbleiben von Daten. Beim Start
  // ohne verbundenes Funkgerät kamen zwei Sekunden lang keine — und das
  // Telefon zog daraufhin rohes I/Q, das Vielfache an Daten, obwohl der
  // Server das fertige Bild sehr wohl liefern konnte, sobald ein Gerät dran
  // war. Am echten Gerät im Log gesehen: „IQ stream subscribed rx 0" direkt
  // nach einem Start, bei dem die Verbindung noch im Aufbau war.
  //
  // Longpath bestätigt das Abonnement mit den geltenden Werten zurück; ein
  // fremder Server (Thetis, ExpertSDR) schweigt dazu. Das ist der richtige
  // Prüfstein.
  clearTimeout(state.iqRueckfall);
  state.iqRueckfall = setTimeout(() => {
    if (!link.st.spektrumBestaetigt) {
      link.send(`iq_start:${state.trx}`);
      state.rueckfall = true;
    }
  }, 2000);
});

// Fertiges Spektrum vom Server — das Telefon rechnet dann gar nichts mehr.
link.addEventListener('spectrum', (e) => {
  const v = e.detail.vals;
  if (!v.length) return;
  // Waehrend des Abstimmens kein neues Bild annehmen — siehe
  // state.bildHalten. Der Zaehler laeuft weiter, damit die Datenrate
  // stimmt; nur das Bild friert ein.
  if (state.bildHalten) { state.hatSpektrumstrom = true; mittelNeu = true; return; }
  state.hatSpektrumstrom = true;
  letzteIq = performance.now();
  if (neueZeilen < 3) neueZeilen++;

  // Die Punktzahl bestimmt der Server (er klemmt unsere Bitte). Also nicht
  // auf N festnageln, sondern nehmen, was kommt.
  mitteln(v);
  hatSpektrum = true;
});
link.addEventListener('ready', () => zeichneBedienung());
// Wann die Verbindung stand: "kein bild" erst, wenn das Bild nach drei
// Sekunden noch fehlt -- vorher ist es schlicht noch nicht da.
let bereitSeit = 0;
link.addEventListener('ready', () => { bereitSeit = performance.now(); });
link.addEventListener('ready', () => spotsBaldHolen(300));

// ── Der Rotor (2026-10-05) ────────────────────────────────────────────────
//
// Das Feld BLEIBT VERSTECKT, bis Longpath einen Rotor meldet. An der QRP
// gibt es keinen, und ein leeres Feld, das nichts kann, ist auf einem
// Telefon reiner Platzverbrauch.
//
// Die Scheibe WAEHLT nur. Gedreht wird erst mit dem Knopf -- dieselbe
// Entscheidung wie bei der Sendetaste: ein Tipp, der sofort einen Mast
// dreht, ist in einer Hosentasche eine schlechte Idee. Und Longpath
// verweigert es ohnehin, solange TciAllowRemoteRotor nicht steht; die
// Ablehnung kommt als `rotor_err:` hier an und wird gezeigt, statt
// verschluckt zu werden.
const rotorSicherung = new RotorSicherung();
let rotorStand = null;
let rotorFeldAn = false;
let rotorTakt = null;
// Kleiner Kompass in der Instrumentenzeile, gezeichnet wie das S-Meter.
const kompassK = kompassRund($('rotorKlein'), 'k');
kompassK(null);
// Die grosse Scheibe im Rotorblatt: derselbe Kompass (2026-11-29, Martins
// Wahl C), darueber gestrichelt die gewaehlte Richtung.
const kompassG = kompassRund($('rotorScheibe'), 'g');
kompassG(null);
{
  const z = document.createElementNS('http://www.w3.org/2000/svg', 'line');
  z.id = 'rotorZiel'; z.setAttribute('class', 'ziel');
  z.setAttribute('x1', '0'); z.setAttribute('y1', '0'); z.setAttribute('hidden', '');
  $('rotorScheibe').appendChild(z);
}

function rotorStricheZeichnen() {
  const g = $('rotorStriche');
  if (!g || g.childElementCount) { return; }
  // Alle 10 Grad ein Strich, alle 30 ein laengerer. Das ist die Teilung
  // jedes Kompasses; eine feinere kann ein Finger ohnehin nicht treffen.
  for (let a = 0; a < 360; a += 10) {
    const haupt = (a % 30) === 0;
    const r1 = haupt ? 78 : 84, r2 = 92;
    const rad = a * Math.PI / 180;
    const l = document.createElementNS('http://www.w3.org/2000/svg', 'line');
    l.setAttribute('x1', (Math.sin(rad) * r1).toFixed(2));
    l.setAttribute('y1', (-Math.cos(rad) * r1).toFixed(2));
    l.setAttribute('x2', (Math.sin(rad) * r2).toFixed(2));
    l.setAttribute('y2', (-Math.cos(rad) * r2).toFixed(2));
    if (haupt) { l.setAttribute('class', 'haupt'); }
    g.appendChild(l);
  }
}

function rotorZeichnen() {
  const ziel = $('rotorZiel');
  const alt = rotorStand && !rotorStand.frisch;
  if (rotorStand) {
    kompassG(rotorStand.grad, !!alt);
    $('rotorGrad').textContent = `${Math.round(rotorStand.grad)}°`;
    $('rotorGrad').classList.toggle('alt', !!alt);
    // Kleiner Kompass in der Instrumentenzeile: dieselben Werte, kein zweiter Weg.
    kompassK(rotorStand.grad, !!alt);
    $('rotorGradK').textContent = `${Math.round(rotorStand.grad)}°`;
    $('rotorGradK').classList.toggle('alt', !!alt);
  }
  const z = rotorSicherung.gilt(performance.now()) ? rotorSicherung.ziel : null;
  if (z === null) { ziel.setAttribute('hidden', ''); }
  else {
    const rad = z * Math.PI / 180;
    ziel.setAttribute('x2', (Math.sin(rad) * 84).toFixed(2));
    ziel.setAttribute('y2', (-Math.cos(rad) * 84).toFixed(2));
    ziel.removeAttribute('hidden');
  }
  const knopf = $('rotorDreh');
  knopf.disabled = (z === null);
  knopf.textContent = (z === null) ? 'RICHTUNG WÄHLEN' : `AUF ${z}° DREHEN`;
  $('rotorStop').classList.toggle('laeuft', !!rotorStand && rotorStand.zustand === DREHT);
  const t = zustandText(rotorStand);
  if (!$('rotorMeldung').classList.contains('warn')) {
    $('rotorMeldung').textContent = t;
  }
}

function rotorHolen() { if (link.ready) { link.send(`rotor:${state.trx}`); } }

// Fuer das Notebook-Panel Rotor / Log (desktop.js, Runde 34): nur lesen.
window.__rotorLage = () => ({ stand: rotorStand, an: rotorFeldAn,
  ziel: rotorSicherung.gilt(performance.now()) ? rotorSicherung.ziel : null });
window.__kompassZiel = (z) => kompassK.ziel(z);   // Runde 144, nur fuers Notebook
// Runde 151: Rechtsklick auf die Rose wie am Mac (buildAimMenu). Die
// gelernten Ziele fragt das Notebook beim Oeffnen bei Longpath ab; gedreht
// wird ueber denselben Weg wie KURZ/LANG, der Server prueft die Freigabe.
let rotorZiele = null;
link.addEventListener('rotorziele', (e) => { rotorZiele = zieleLesen((e.detail || {}).args || []); });
window.__zielMenue = (ziel) => zielMenue(rotorZiele, ziel);
window.__rotorZieleFragen = () => { if (link.ready) { link.send('rotor_ziele:;'); } };
window.__zielDrehen = (g) => wegDrehen({ dataset: { grad: String(g) }, disabled: false });
window.__peilung = () => (rotorRufGefragt
  ? Object.assign({ ruf: rotorRufGefragt }, ft8Peilungen.get(rotorRufGefragt) || {}) : null);
window.__peilen = (text) => rotorPeilen(text);
window.__qrz = (ruf) => qrzOeffnen(ruf);
link.addEventListener('rotor', (e) => {
  const st = standLesen((e.detail || {}).args || []);
  if (!st) { return; }
  // Runde 154: im Notebook die Statuszeile wie am Mac bei jedem Wechsel.
  const sz = statusZeile(rotorStand, st);
  if (sz && istNb()) {
    $('qsoMeldung').textContent = sz.text;
    $('qsoMeldung').className = sz.warn ? 'warn' : '';
  }
  rotorStand = st;
  if (!rotorFeldAn) {
    // Erst jetzt zeigen: davor wussten wir nicht, ob es ueberhaupt einen gibt.
    rotorFeldAn = true;
    rotorStricheZeichnen();
    $('rotorFeld').removeAttribute('hidden');
    $('kompassBox').removeAttribute('hidden');
  }
  rotorZeichnen();
});

link.addEventListener('rotorok', (e) => {
  $('rotorMeldung').classList.remove('warn');
  $('rotorMeldung').textContent = /^stop$/i.test(((e.detail || {}).text || '').trim()) ? 'ANGEHALTEN' : 'ANGENOMMEN';
  // Gleich nachfragen: der Rotor meldet den Zustand `dreht` erst, wenn er
  // wirklich anlaeuft.
  setTimeout(rotorHolen, 400);
});

link.addEventListener('rotorfehler', (e) => {
  const t = ((e.detail || {}).text || '').trim();
  // "kein rotor" ist kein Fehler des Bedieners -- dann gibt es hier einfach
  // keinen, und das Feld bleibt weg.
  if (/kein rotor/i.test(t)) { return; }
  // Nicht nur DASS es abgelehnt wurde, sondern wo der Schalter sitzt.
  // Siehe fehlerText() in rotor.js.
  $('rotorMeldung').textContent = rotorFehlerText(t);
  $('rotorMeldung').classList.add('warn');
  rotorSicherung.verwerfen();
  rotorZeichnen();
});

$('rotorScheibe').addEventListener('pointerup', (e) => {
  const r = $('rotorScheibe').getBoundingClientRect();
  if (!r.width) { return; }
  // In die Koordinaten der Scheibe umrechnen: Mitte ist 0/0, y nach unten.
  const x = (e.clientX - r.left) - r.width / 2;
  const y = (e.clientY - r.top) - r.height / 2;
  // Der Mindestradius ist in Bildpunkten der ANZEIGE, nicht des viewBox --
  // darum auf die tatsaechliche Breite bezogen.
  const g = peilungAus(x, y, r.width * 0.12);
  if (g === null) { return; }
  rotorSicherung.waehle(g, performance.now());
  $('rotorMeldung').classList.remove('warn');
  $('rotorMeldung').textContent = '';
  rotorZeichnen();
});

$('rotorDreh').addEventListener('click', () => {
  const z = rotorSicherung.bestaetige(performance.now());
  if (z === null) { rotorZeichnen(); return; }
  if (!link.ready) {
    $('rotorMeldung').textContent = 'keine Verbindung — nicht gedreht';
    $('rotorMeldung').classList.add('warn');
    return;
  }
  link.send(`rotor_to:${z}`);
  $('rotorMeldung').classList.remove('warn');
  $('rotorMeldung').textContent = 'wird gesendet …';
  rotorZeichnen();
});

// STOP: kein Zwei-Griff wie beim Drehen -- Anhalten richtet keinen Schaden
// an, und wer es braucht, braucht es sofort. Ein gewaehltes Ziel verfaellt.
$('rotorStop').addEventListener('click', () => {
  rotorSicherung.verwerfen();
  if (!link.ready) {
    $('rotorMeldung').textContent = 'keine Verbindung — nicht angehalten';
    $('rotorMeldung').classList.add('warn');
    rotorZeichnen();
    return;
  }
  link.send('rotor_stop:');
  $('rotorMeldung').classList.remove('warn');
  $('rotorMeldung').textContent = 'wird gesendet …';
  rotorZeichnen();
});

// Zwei Sekunden: ein Rotor braucht fuer ein Grad laenger als das, und
// haeufiger zu fragen kostet nur Leitung.
rotorTakt = setInterval(rotorHolen, 2000);
link.addEventListener('ready', () => setTimeout(rotorHolen, 500));

// ── Die Antenne (2026-11-29, Entwurf A) ───────────────────────────────────
//
// Eine Pille zeigt RX und TX; ein Tipp oeffnet die Auswahl mit beiden
// Reihen. Angeboten wird NUR, was Longpath als Liste des Geraets meldet
// (`antenna_list:`) -- die Flex hat kein ANT3, und eine Seite, die es
// trotzdem anbietet, verspricht etwas, das der Draht nicht tut. Geschaltet
// wird erst mit der Bestaetigung `antenna_ist:`, nicht beim Tippen: die
// Pille zeigt, was Longpath sagt, nicht was hier gewuenscht wurde.
const ant = { liste: null, stand: null, alt: false, warte: null, offen: false, nur: null };

// Am Notebook wie am Mac (RxApplet, Runde 71): zwei flache Knoepfe, RX blau,
// TX rot, IMMER beide -- auch wenn sie gleich sind. Jeder oeffnet nur seine
// Liste, und eine Wahl schliesst sie wieder wie das QMenu.
function antNb() { return document.body.classList.contains('nb'); }

function antSendet() { return link.ready && (link.st.mox || link.st.tune); }

function antZeigen() {
  const da = !!(ant.liste && (ant.liste.rx.length || ant.liste.tx.length));
  const sichtbar = da || ant.alt;
  $('antZeile').hidden = !sichtbar;
  $('antCaps').hidden = !sichtbar;
  const pille = $('antPille');
  if (ant.alt) {
    pille.textContent = 'ANT —';
    pille.classList.add('tot');
    pille.disabled = true;
    $('antHinweis').textContent = ALT_HINWEIS;
  } else {
    pille.classList.remove('tot');
    pille.disabled = !da;
    $('antHinweis').textContent = '';
    // Namen kommen vom Server: als Text einsetzen, nie als HTML.
    const t = pillenText(ant.stand);
    pille.textContent = '';
    const teil = (klein, name) => {
      if (klein) { const k = document.createElement('small'); k.textContent = klein; pille.append(k); }
      pille.append(document.createTextNode(name));
    };
    if (antNb()) {
      const st = ant.stand || {};
      for (const [k, n] of [['antNbRx', st.rx], ['antNbTx', st.tx]]) {
        const s = document.createElement('span');
        s.className = k;
        s.textContent = n || '—';
        pille.append(s);
      }
    } else if (t.tx) { teil('RX', t.rx); teil('TX', t.tx); } else { teil('', t.rx); }
  }
  pille.classList.toggle('on', ant.offen);
  antLeiste();
  if (!da && ant.offen) { antZu(); }
  if (ant.offen) { antBlattFuellen(); }
}

// Die ANT-Gruppe der Leiste am Notebook wie CommandBar::buildAntennaGroup
// (2026-12-07): vier Pillen, ein Tipp stellt Empfangs- und, wo das Gerät sie
// als Sendeantenne kennt, auch die Sendeantenne. Angeboten wird nur, was
// `antenna_list:` nennt; die eingestellte tritt an die vierte Stelle.
function antLeiste(neu) {
  const el = $('antBar');
  if (!el) { return; }
  const liste = ant.liste && !ant.alt ? ant.liste.rx : [];
  const an = (ant.stand || {}).rx || '';
  let vier = liste.slice(0, 4);
  if (an && liste.includes(an) && !vier.includes(an)) { vier[3] = an; }
  const schl = vier.join(',') + '|' + an;
  if (!neu && el.dataset.schl === schl) { return; }
  el.dataset.schl = schl;
  el.innerHTML = '';
  for (const n of vier) {
    const b = document.createElement('div');
    b.className = 'chip' + (n === an ? ' on' : '');
    b.textContent = n;
    b.onclick = () => {
      antWaehlen(false, n);
      if (ant.liste.tx.includes(n) && n !== (ant.stand || {}).tx && !antSendet()) { antWaehlen(true, n); }
    };
    el.append(b);
  }
  if (el.parentElement) { el.parentElement.hidden = !vier.length; }
}
document.addEventListener('antbar', () => antLeiste(true));

function antBlattFuellen() {
  // Nur neu bauen, wenn sich Liste oder Auswahl geaendert hat (02.12.2026).
  // Vorher wurden die Knoepfe bei JEDER Statuszeile (S-Meter, mehrmals je
  // Sekunde) ersetzt; ein Tipp, der in so einen Neubau fiel, ging verloren --
  // Betreiber: "man muss oefters klicken".
  const st0 = ant.stand || {};
  const schluessel = JSON.stringify([ant.liste, st0.rx, st0.tx]);
  const neu = schluessel !== ant.gebaut;
  ant.gebaut = schluessel;
  const reihe = (ziel, liste, an, senden) => {
    if (!neu) { return; }
    const el = $(ziel);
    el.innerHTML = '';
    for (const n of liste) {
      const b = document.createElement('button');
      b.type = 'button';
      b.className = 'chip' + (n === an ? ' on' : '');
      b.textContent = n;
      b.addEventListener('click', () => antWaehlen(senden, n));
      el.append(b);
    }
  };
  const st = ant.stand || {};
  reihe('antRx', ant.liste.rx, st.rx, false);
  reihe('antTx', ant.liste.tx, st.tx, true);
  $('antTx').hidden = $('antTxCaps').hidden = !ant.liste.tx.length || ant.nur === 'rx';
  $('antRx').hidden = $('antRxCaps').hidden = ant.nur === 'tx';
  // Beim Senden schaltet Longpath die Sendeantenne nicht um. Die Reihe
  // bleibt sichtbar (man soll sehen, worueber gesendet wird), ist aber
  // gedaempft und schickt nichts.
  const sperre = antSendet();
  $('antTx').classList.toggle('antGesperrt', sperre);
  if (sperre) {
    $('antMeldung').textContent = antFehlerText('senden laeuft');
  } else if ($('antMeldung').dataset.sperre === '1') {
    $('antMeldung').textContent = '';
  }
  $('antMeldung').dataset.sperre = sperre ? '1' : '';
  $('antGeraet').textContent = link.st.device || '';
}

function antAuf() {
  if (!ant.liste) { return; }
  ant.offen = true;
  $('antMeldung').textContent = '';
  $('antBlatt').hidden = false;
  $('antSchleier').hidden = document.body.classList.contains('dt');
  if (document.body.classList.contains('dt')) {
    // Am Desktop unter der Pille, rechtsbuendig an ihr.
    const r = $('antPille').getBoundingClientRect();
    const b = $('antBlatt');
    b.style.top = (r.bottom + window.scrollY + 8) + 'px';
    b.style.left = Math.max(8, r.right + window.scrollX - 330) + 'px';
    // Am Notebook wie das QMenu: links buendig unter dem gedrueckten Knopf.
    const k = antNb() && ant.nur && $('antPille').querySelector(ant.nur === 'tx' ? '.antNbTx' : '.antNbRx');
    if (k) {
      const kr = k.getBoundingClientRect();
      b.style.left = Math.max(8, Math.min(kr.left + window.scrollX, window.innerWidth - b.offsetWidth - 8)) + 'px';
    }
  } else {
    $('antBlatt').style.top = $('antBlatt').style.left = '';
  }
  antZeigen();
}

function antZu() {
  ant.offen = false;
  ant.gebaut = null;
  $('antBlatt').hidden = true;
  $('antSchleier').hidden = true;
  $('antPille').classList.remove('on');
}

function antWaehlen(senden, name) {
  if (!link.ready) { $('antMeldung').textContent = 'keine Verbindung — nicht umgeschaltet'; return; }
  if (senden && antSendet()) { return; }
  link.send(`antenna_${senden ? 'tx' : 'rx'}:${state.trx},${name}`);
  $('antMeldung').textContent = '';
  if (antNb()) { antZu(); }
}

function antHolen() {
  if (!link.ready) { return; }
  link.send('antenna_list:');
  link.send(`antenna:${state.trx}`);
  // Ein aelteres Longpath kennt den Befehl nicht und schweigt. Dann ein
  // leiser Hinweis -- kein Fehler, der Bediener hat nichts falsch gemacht.
  clearTimeout(ant.warte);
  ant.warte = setTimeout(() => {
    if (!ant.liste) { ant.alt = true; antZeigen(); }
  }, ANT_WARTE_MS);
}

link.addEventListener('antliste', (e) => {
  ant.liste = listeLesen((e.detail || {}).args || []);
  ant.alt = false;
  antZeigen();
});
link.addEventListener('antist', (e) => {
  const st = istLesen((e.detail || {}).args || []);
  if (!st || st.trx !== state.trx) { return; }
  ant.stand = st;
  antZeigen();
});
link.addEventListener('antok', () => { $('antMeldung').textContent = ''; });
link.addEventListener('antfehler', (e) => {
  $('antMeldung').textContent = antFehlerText((e.detail || {}).text || '');
  if (!ant.offen && ant.liste) { antAuf(); }
});
link.addEventListener('state', () => { if (ant.offen) { antBlattFuellen(); } });
link.addEventListener('ready', () => setTimeout(antHolen, 300));
$('antPille').addEventListener('click', (e) => {
  const nur = !antNb() ? null
    : e.target.closest('.antNbTx') ? 'tx' : e.target.closest('.antNbRx') ? 'rx' : null;
  if (ant.offen && ant.nur === nur) { antZu(); return; }
  ant.nur = nur;
  ant.gebaut = null;
  antAuf();
});
$('antSchleier').addEventListener('click', antZu);
document.addEventListener('keydown', (e) => { if (e.key === 'Escape' && ant.offen) { antZu(); } });
// Am Desktop schliesst ein Klick daneben.
document.addEventListener('pointerdown', (e) => {
  if (!ant.offen || !document.body.classList.contains('dt')) { return; }
  if ($('antBlatt').contains(e.target) || $('antPille').contains(e.target)) { return; }
  antZu();
});

// ── Zurueck aus dem Hintergrund (2026-10-05) ──────────────────────────────
//
// Bis hierher behandelte die Seite das Entsperren GAR NICHT. Was dabei
// wirklich passiert:
//
//   * Der WebSocket ist tot, aber `onclose` kommt erst, wenn das System die
//     Seite wieder auftaut -- und der Wiederholungsabstand ist inzwischen
//     auf 10 s gewachsen. Man sieht sekundenlang nichts, obwohl das
//     Funkgeraet bereit ist.
//   * Der AudioContext ist von iOS angehalten; niemand weckt ihn.
//   * Wasserfall und S-Meter zeigen den Stand von VOR dem Sperren, ohne das
//     zu sagen. Das ist dieselbe Gattung Luege wie ein stehender
//     Wasserfall: er behauptet ein leeres Band, und danach wird nicht
//     gerufen.
//
// Die Abonnements selbst muessen hier nicht erneuert werden -- sie haengen
// am `open`-Ereignis und kommen mit der neuen Verbindung von selbst.
let warVerborgen = false;

function aufwachen() {
  const stille = performance.now() - letzteIq;

  // 1. Das Bild als alt kennzeichnen, BEVOR etwas anderes passiert. Der
  //    Strich ist derselbe, den ein Bandwechsel zieht: oben das Neue, unten
  //    das Alte. Ohne ihn sieht ein zehn Minuten alter Wasserfall aus wie
  //    ein lebendiger.
  if (bildIstAlt(stille)) {
    wasserfallSchnitt();
    state.hatSpektrumstrom = false;
  }

  // 2. Sofort neu verbinden, wenn noetig (Entscheidung in aufwachen.js).
  link.nachDemAufwachen(stille);

  // 3. Den Ton wecken. iOS haelt den AudioContext beim Sperren an, und ein
  //    angehaltener Kontext ruft seinen Rueckruf nie wieder auf -- der Ton
  //    bliebe stumm, bis jemand TON AUS und wieder EIN drueckt.
  if (state.audio && state.audio.state === 'suspended') {
    state.audio.resume().catch(() => { /* ohne Zutun des Bedieners nicht erlaubt */ });
  }

  // 4. Die Spots gehoeren ebenfalls aufgefrischt: waehrend des Schlafens
  //    sind welche abgelaufen und neue gekommen.
  spotsBaldHolen(400);
}

document.addEventListener('visibilitychange', () => {
  if (document.hidden) { warVerborgen = true; return; }
  if (!warVerborgen) { return; }
  warVerborgen = false;
  aufwachen();
});

// Nicht jedes System meldet `visibilitychange` zuverlaessig, wenn die Seite
// aus dem Ruhezustand kommt -- `pageshow` mit `persisted` ist der zweite
// Weg, und `focus` der dritte. Mehrfaches Aufwachen schadet nicht: die
// Entscheidung in aufwachen.js wirft eine lebendige Verbindung nicht weg.
window.addEventListener('pageshow', (e) => { if (e.persisted) { aufwachen(); } });
window.addEventListener('focus', () => { if (warVerborgen) { warVerborgen = false; aufwachen(); } });
link.addEventListener('state', () => {
  // Der Server hat das letzte Wort über die Rate. Weicht sie von unserer
  // Bitte ab, muss das Worklet es erfahren — sonst stimmt die Tonhöhe nicht.
  const r = link.st.audioRate;
  if (r && r !== state.audioRate) {
    state.audioRate = r;
    if (state.node) { state.node.port.postMessage({ type: 'rate', value: r }); }
  }
  zeichneKopf(); zeichneBedienung();
});

// Verbindung weg: Kopplungsblatt zurueckholen, aber erst nach einer Weile —
// ein kurzer Aussetzer soll den Bediener nicht aus der Bedienung werfen.
let wegSeit = 0;
setInterval(() => {
  // „Socket offen" ist KEIN Mass fuer verbunden.
  //
  // Aus dem Netz nimmt Longpath die Verbindung an und schweigt dann, bis
  // `auth:` kommt (TciServer.cpp:1961) — der Socket steht auf 1, waehrend
  // nichts geht. Hier stand genau diese Pruefung, also galt der Zustand als
  // verbunden, `wegSeit` wurde jede Sekunde zurueckgesetzt, und das
  // Kopplungsblatt kam NIE zurueck. Am 2026-10-02 stand das Telefon dadurch
  // vor einer toten Seite ohne jedes Eingabefeld: kein Ton, kein Bild, keine
  // Stelle, an der man das Token haette eintippen koennen.
  //
  // Ueber die Bruecke konnte das nicht auffallen — dort kam jede Verbindung
  // aus Loopback, und Loopback verlangt kein Token.
  //
  // Massstab ist darum `ready`: erst der Init-Burst heisst verbunden.
  const offen = link.ws && link.ws.readyState === 1 && link.ready;
  // Steht der Socket, fehlt aber die Antwort, ist die Lage eindeutig und
  // muss nicht ausgesessen werden. Nur ein echter Abriss bekommt die lange
  // Schonfrist, damit ein kurzer WLAN-Huepfer niemanden aus der Bedienung wirft.
  const frist = (link.ws && link.ws.readyState === 1) ? 6000 : 12000;
  if (!offen && link.wanted) {
    if (!wegSeit) wegSeit = Date.now();
    if (Date.now() - wegSeit > frist) {
      $('koppeln').classList.add('an');
      $('fehler').textContent = koppelGrund();
    }
  } else {
    wegSeit = 0;
    // Und wieder WEG damit, sobald es wieder geht.
    //
    // Hier stand nur `wegSeit = 0`. Die Seite holt sich die Verbindung nach
    // einem Abriss von selbst zurueck (am 2026-10-03 gemessen: Server weg bei
    // 14 s, Blatt kommt bei 28 s, wieder verbunden bei 43 s) — aber das Blatt
    // blieb liegen. Der Bediener saesse vor einem laufenden Empfaenger und
    // einem Blatt, das nach der Adresse fragt, und muesste raten, ob es nun
    // geht. Genau diese Sorte Zweideutigkeit hat heute schon zwei Stunden
    // gekostet.
    //
    // Es gibt keinen Weg, das Blatt absichtlich zu oeffnen; es erscheint nur
    // bei einem Abriss. Darum ist Zumachen bei `ready` immer richtig.
    // Nicht zumachen, wenn der Bediener das Blatt selbst geoeffnet hat
    // (Tipp auf den Namen oben links): er tippt dort gerade ein Token.
    if ($('koppeln').classList.contains('an') && !blattVonHand) {
      $('koppeln').classList.remove('an');
      $('fehler').textContent = '';
    }
  }
}, 1000);

// Das Eingabeblatt gezielt oeffnen -- ein Tipp auf den Namen oben links.
// Bisher kam es nur nach einem Abriss von selbst und ging bei `ready` von
// selbst wieder zu; wer ein neues Token eintragen wollte, bekam es nie
// zu fassen, weil die Seite zwischendurch neu verband (2026-11-21).
let blattVonHand = false;
$('station').addEventListener('click', () => {
  blattVonHand = true;
  $('koppeln').classList.add('an');
  $('adresse').value = gespeichert() || $('adresse').value;
  $('token').value = tokenLesen();
  $('fehler').textContent = 'Neues Token eintragen und auf Verbinden tippen.';
  $('token').focus();
});

// Warum es nicht klappt — in einem Satz, den man auf einem Telefon lesen kann.
//
// Bis 2026-09-30 stand hier eine einzige Meldung, und die war ausgerechnet
// abgeschaltet, sobald ein Token gesetzt war: `if (!link.ready && !state.token)`.
// Also genau im haeufigsten Fall — Token falsch oder veraltet — schwieg die
// Seite und liess den Bediener raten (Durchsicht 2026-09-30).
// Die Flex-Bruecke am Server weicht, solange Longpath am Mac die Flex hat,
// und sagt das mit `tx_err:Flex ist am Mac in Benutzung` (flex_tci.py,
// `Belegt`). Bis 05.12. kam dieser Satz nur bei der Sendetaste an; das
// Blatt sagte „Keine Antwort", obwohl alles antwortete -- Martin sah es
// live, als Longpath am Mac lief.
let belegtZuletzt = 0;
link.addEventListener('txfehler', (e) => {
  const t = (e.detail && e.detail.text) || '';
  if (!link.ready && /in Benutzung/i.test(t)) { belegtZuletzt = Date.now(); }
});

// PK-Zeile der Instrumente wie InstrumentFooter am Mac (QHBoxLayout,
// Abstand 14): sie endet 14 px vor dem Wert und wird abgeschnitten, wenn
// es eng wird -- nie liegt der Wert darueber. Im 200 px schmalen S-Meter
// stand das grosse „S4" bis 05.12. mitten auf „PK S5". Die Breite des
// Werts waechst nur, wie setValueText() sie reserviert.
const pkWertBreite = {};
function pkRaum(pkId, wertId) {
  const pk = $(pkId), wert = $(wertId);
  if (!pk || !wert || !istNb() || !pk.offsetParent) { return; }
  const box = pk.offsetParent.getBoundingClientRect();
  const w = wert.getBoundingClientRect();
  if (!w.width) { return; }
  pkWertBreite[wertId] = Math.max(pkWertBreite[wertId] || 0, w.width);
  const rechts = Math.max(0, Math.round(box.right - w.right + pkWertBreite[wertId] + 14));
  if (pk.style.right !== rechts + 'px') { pk.style.right = rechts + 'px'; }
  // Passt „PK S9+10" nicht ganz zwischen Beschriftung und Wert, lieber ganz
  // weg als abgeschnitten -- im schmalen Panel stand sonst nur „PI" da
  // (Martins Bild 07.12.).
  const passt = pk.scrollWidth <= pk.clientWidth + 1;
  const vis = passt ? '' : 'hidden';
  if (pk.style.visibility !== vis) { pk.style.visibility = vis; }
}

function koppelGrund() {
  if (belegtZuletzt && Date.now() - belegtZuletzt < 20000) {
    return 'Die Flex ist gerade in Longpath am Mac in Benutzung. '
         + 'Sobald Longpath sie freigibt, verbindet die App von selbst.';
  }
  // Der Server trennt mit 1008 und Klartext, wenn dreimal falsch angemeldet
  // wurde. Das ist die eindeutigste Auskunft, die es gibt.
  if (link.schliessCode === 1008) {
    return (link.schliessGrund || 'Abgewiesen')
         + '. Das Token stimmt nicht — neues holen unter Setup → TCI Server.';
  }
  if (state.token && !link.st.angemeldet) {
    return 'Longpath antwortet, nimmt das Token aber nicht an. '
         + 'In Setup → TCI Server ein neues erzeugen und hier eintragen.';
  }
  // Socket steht, aber wir haben gar kein Token zu bieten — der haeufigste
  // Fall nach dem Umstellen auf die Netzadresse. Das ist keine „keine
  // Antwort", sondern eine klare Forderung, und sie gehoert auch so gesagt.
  if (!state.token && link.ws && link.ws.readyState === 1) {
    return 'Longpath ist erreichbar, verlangt aber ein Token. '
         + 'In Setup → TCI Server auf „New" tippen und den Code hier eintragen.';
  }
  if (!state.token) {
    return 'Keine Antwort. Ist Longpath ins Netz gebunden? '
         + 'Dann braucht es das Token aus Setup → TCI Server.';
  }
  return 'Keine Antwort. Laeuft Longpath, und ist die Adresse richtig?';
}

// ── Selbstmeldung (2026-09-30) ──────────────────────────────────────────────
//
// Ein Telefon hat keine Konsole, die jemand lesen koennte, und Vorlesen
// lassen ist muehsam und fehleranfaellig. Also meldet die Seite einmal
// nach dem Start, wie es um ihre Tonkette steht — reine Zustandszahlen,
// kein Inhalt, und nur an den Rechner, von dem sie geladen wurde.
async function melde(anlass) {
  const C = state.audio, K = state.node && state.node._kern;
  const d = {
    sicher: window.isSecureContext,
    // Ob die Wiedergabe-Sitzung gesetzt werden konnte. Ohne sie gehorcht der
    // Ton dem Stummschalter, und das sieht von aussen aus wie "kein Ton",
    // obwohl die ganze Kette tadellos laeuft.
    // Drei Zustaende, nicht zwei. Am 2026-10-03 meldete die Seite beim Start
    // `sitzung=behelf`, und das las sich wie der Fehler vom selben Morgen
    // (Ton gehorcht dem Stummschalter) — dabei war die Sitzung zu diesem
    // Zeitpunkt nur noch gar nicht gesetzt worden; das passiert erst beim
    // Tonstart. Ein Diagnosefeld, das einen Befund meldet, wo keiner ist,
    // schickt die Fehlersuche in die falsche Richtung. Dasselbe Muster, das
    // dieser Tag sechsmal in der Anzeige hatte, hier im eigenen Werkzeug.
    sitzung: state.sitzungGesetzt === null ? 'nicht versucht'
           : state.sitzungGesetzt ? 'playback' : 'behelf',
    weg: state.tonWeg || 'keiner',
    fehler: state.tonFehler || '-',
    ctx: C ? C.state : 'kein ctx',
    ctxRate: C ? C.sampleRate : 0,
    takte: state.tonTakte || 0,          // wurde onaudioprocess je gerufen?
    af: state.gain ? +state.gain.gain.value.toFixed(2) : -1,
    afPct: state.afPct,
    rahmen: link.bytes.audio,
    // Abstand Rauschboden -> staerkster Punkt. Unter 10 dB kommt keine HF an.
    hfdb: state.hfAbstand === null ? -1 : +state.hfAbstand.toFixed(1),
    tonTyp: link.st.audioTypRahmen,
    rate: link.st.audioRate,
    vorrat: K ? K.have : -1,
    ziel: K ? K.target : -1,
    anlauf: K ? K.anlauf : '-',
    leer: K ? K.starved : -1,
    ready: link.ready,
  };
  // Pegel an beiden Horchposten — in dBFS, gerundet.
  const pegel = (an) => {
    if (!an) { return 'kein'; }
    const z = new Float32Array(an.fftSize);
    an.getFloatTimeDomainData(z);
    let s = 0; for (let i = 0; i < z.length; i++) { s += z[i] * z[i]; }
    const rms = Math.sqrt(s / z.length);
    return rms > 0 ? Math.round(20 * Math.log10(rms)) : 'still';
  };
  d.vorDeckel  = pegel(state.mess1);
  d.nachDeckel = pegel(state.mess2);
  d.ausgabe    = (C && C.destination) ? C.destination.channelCount : -1;
  d.anlass = anlass || 'start';
  const q = Object.entries(d).map(([k, v]) => k + '=' + encodeURIComponent(String(v))).join('&');
  try { await fetch('/melde?' + q); } catch (e) {}
}
setTimeout(() => melde('start'), 12000);

// ── Bildschleife ────────────────────────────────────────────────────────────
// ── Was ein Tipp auf ein Rufzeichen bedeutet (2026-10-05) ────────────────
//
// Betreiber am 2026-10-05: einmal tippen schlaegt bei QRZ nach, zweimal
// traegt ins Logblatt ein. Auf dem STRICH bleibt es beim Abstimmen -- dort
// steht die Frequenz, auf der Schrift steht das Rufzeichen.
const spotTipp = { ruf: null, wann: 0, frist: null };

/** QRZ in einem neuen Reiter. Verlaesst die App -- das ist dem Bediener
 *  bewusst, er hat danach gefragt. */
function qrzOeffnen(ruf) {
  if (!ruf) { return; }
  // `noopener` ist kein Beiwerk: ohne das bekaeme die fremde Seite ueber
  // `window.opener` einen Griff auf diese hier.
  window.open(`https://www.qrz.com/db/${encodeURIComponent(ruf)}`,
              '_blank', 'noopener,noreferrer');
}

/** Das QSO-Blatt mit schon eingetragenem Rufzeichen. */
function qsoOeffnenMit(ruf) {
  qsoOeffnen();
  if (!ruf) { return; }
  const feld = $('qsoRuf');
  feld.value = ruf;
  // Die Dupe-Abfrage lebt am `input`-Ereignis -- von Hand gesetzte Werte
  // loesen das nicht aus. Ohne diese Zeile stuende das Rufzeichen da und
  // niemand haette nachgesehen, ob es schon im Logbuch steht.
  feld.dispatchEvent(new Event('input', { bubbles: true }));
}

// Der Ton hat Vorrang vor dem Bild.
//
// Am Telefon ist die Seite kein sicherer Kontext, also laeuft der Ton ueber
// einen ScriptProcessorNode -- im HAUPTFADEN, demselben, der hier zeichnet.
// Wer dort 20 ms lang malt, waehrend der Tonblock faellig ist, bekommt eine
// Luecke. Der Tonkern kann dagegen nichts tun: seine Anlaufsperre, der
// sanfte Gleichlauf und die Notbremse setzen alle voraus, dass er ueberhaupt
// aufgerufen WIRD.
//
// Die Bremse laesst Bilder aus, solange der Vorrat knapp ist -- aber nie mehr
// als 15 am Stueck. Ein Wasserfall, der stehenbleibt, ist von einem toten
// Empfang nicht zu unterscheiden, und das waere der schlimmere Fehler.
const zeichenbremse = new Zeichenbremse();

function schleife(t) {
  mitteVerfolgen();
  if (zeichenbremse.darfZeichnen({
        vorrat: state.tonVorrat,
        ziel: state.tonZiel,
        imHauptfaden: state.tonImHauptfaden === true,
      })) {
    zeichneBild();
  }
  const r = link.tickRates(t);
  // Alles zusammen, was die Leitung kostet — auch das Spektrum, das anfangs
  // fehlte und die Anzeige zu günstig aussehen liess.
  const gesamt = r.iq + r.audio + r.spec + r.text;
  $('rate').textContent = gesamt ? (gesamt + ' kB/s') : '';
  // Kommt kein Bild, steht hier WARUM — nicht nur eine fehlende Zahl.
  //
  // Am 2026-10-01 blieb der Wasserfall schwarz, waehrend Ton und
  // Signalpegel liefen, und nichts auf der Seite sagte, woran es lag
  // (Ursache war: die installierte Longpath-Fassung kannte den Befehl
  // `spectrum_start` gar nicht). Dieselbe Stille entsteht, wenn in
  // Longpath schlicht kein Funkgeraet verbunden ist. Ein leerer Kasten
  // laesst den Operator raten; ein Satz nicht.
  //
  // Kommt ein Bild, aber ohne jedes Signal darin, steht das jetzt auch da —
  // siehe state.hfAbstand. 15 dB als Grenze, aus Messungen vom 2026-10-03
  // und nicht geschaetzt: SunSDR2 QRP ohne Antenne 7/8/10 dB, ANVELINA mit
  // Antenne 28/36/39 dB. Dazwischen liegt eine breite Luecke.
  //
  // Die erste Fassung stand bei 10 dB und schwieg darum ausgerechnet bei
  // exakt 10,0 dB — gemessen am QRP ohne Antenne, bei einem zu 100 %
  // stillen Tonstrom. Eine Kante an der falschen Stelle ist schlimmer als
  // keine.
  const bildLaeuft = r.spec > 0 || r.iq > 0;
  // Waehrend gesendet wird, ist der Empfaenger stumm. "nur rauschen —
  // antenne?" waere dann die falsche Erklaerung fuer etwas, das die
  // Sendezeile daneben schon richtig benennt; dieselbe Regel wie bei
  // "stockt" ohne Tonstrom.
  const sendetGerade = link.ready && (link.st.mox || link.st.tune);
  const nurRauschen = bildLaeuft && !sendetGerade && state.hfAbstand !== null
                      && state.hfAbstand < 15;
  $('fussBild').className = ((!bildLaeuft && performance.now() - bereitSeit > 3000) || nurRauschen) ? 'warn' : '';
  $('fussBild').textContent =
      nurRauschen ? ('nur rauschen (' + state.hfAbstand.toFixed(0) + ' dB) — antenne?')
    : r.spec ? (r.spec + ' kB/s bild')
    : r.iq   ? (r.iq + ' kB/s bild (roh)')
    : link.ready && performance.now() - bereitSeit > 3000 ? 'kein bild — funkgerät verbunden?'
    : '';
  // Der Ton bekommt die Wahrheit, nicht nur eine Byte-Zahl: eine Datenrate
  // ohne hoerbaren Ton hat am 2026-09-30 eine ganze Messreihe wertlos
  // gemacht. Faellt der Ton aus, steht das hier — und nicht nur in einer
  // Konsole, die auf einem Telefon niemand sieht.
  // Ueber den Fernweg zaehlt `link.rate.audio` das, was aus dem
  // Opus-Dekoder HERAUSKOMMT (48 kHz Int16), nicht das, was uebertragen
  // wurde. Die Leitung selbst weiss es besser und sagt es hier.
  const fern = link.ws && link.ws.ton === 'opus' ? link.ws : null;
  const tonKbs = fern ? fern.tonKbs : r.audio;
  $('fussTon').textContent = state.tonFehler
    ? state.tonFehler
    : !state.node ? (istNb() ? 'Ton aus — auf „Ton" tippen' : 'Ton aus — auf TON EIN tippen')
    : (tonKbs ? tonKbs + ' kB/s ton' + (fern ? ' (opus)' : '')
                 + (state.tonWeg === 'scriptprocessor' ? ' (ersatzweg)' : '')
               : '');
  // Stottert der Ton gerade, steht das da — sonst sucht man es im Funkgeraet.
  //
  // Nur bei STEHENDER Verbindung: ohne Gegenstelle laeuft die Tonkette
  // selbstverstaendlich leer, und "stockt" waere dann die falsche Erklaerung
  // fuer etwas, das die Fusszeile daneben schon richtig benennt
  // ("getrennt"). Genau so am 2026-09-30 gesehen.
  // Nur melden, wenn ueberhaupt ein Tonstrom laeuft. Ohne Strom laeuft die
  // Kette selbstverstaendlich leer — "stockt" waere dann die falsche
  // Erklaerung fuer "es kommt nichts", und sie stuende dauerhaft da. Die
  // Pruefung auf link.ready allein genuegte nicht: die Verbindung kann
  // stehen, ohne dass Ton abonniert ist.
  if (link.ready && !sendetGerade && r.audio > 0 && !state.tonFehler
      && state.tonLeerlaufZuletzt
      && performance.now() - state.tonLeerlaufZuletzt < 2000) {
    $('fussTon').textContent += ' ⚠ stockt';
  }
  $('fussTon').className = state.tonFehler ? 'warn' : '';
  // Am Notebook kuerzt die Fussleiste die Hinweise mit „…“ (05.12.): beim
  // Darueberfahren steht der ganze Satz da. Nur bei Aenderung setzen.
  for (const id of ['fussBild', 'fussTon']) {
    const el = $(id);
    if (el && el.title !== el.textContent) { el.title = el.textContent; }
  }
  // Eine Verbindung kann formal offen stehen und trotzdem tot sein — WLAN
  // weg, Rechner im Ruhezustand, Longpath beendet. Der Socket merkt das erst
  // nach Minuten. Bis 2026-09-30 zeigte die Seite derweil gruen und
  // '◆ gekoppelt' (Durchsicht). Also an den DATEN messen, nicht am Socket:
  // der Server schickt Messwerte alle 200 ms, drei Sekunden Stille sind
  // eindeutig.
  const still = link.ready && link.letzteDaten
              && (performance.now() - link.letzteDaten > 3000);
  $('fussStatus').textContent = still ? '◆ keine Daten'
                              : link.ready ? '◆ gekoppelt'
                              : (link.ws && link.ws.readyState === 1) ? '◆ verbinde…' : '◇ getrennt';
  $('fussStatus').className = still ? 'warn' : (link.ready ? 'ok' : '');

  // ── Wenn die Station sendet, darf die Seite das nicht verschweigen ──────
  //
  // `trx:` und `tune:` werden seit dem Anfang mitgelesen (tci.js) und waren
  // bis hierher nirgends verwendet: die Seite WUSSTE, dass gesendet wird,
  // und sagte nichts. Fuer eine Fernbedienung, die nur hoert, ist das die
  // unangenehmste Form von Stille — Wasserfall leer, Ton weg, S-Meter
  // unten, und nichts erklaert es. Genau dieselbe Gattung Fehler wie das
  // eingefrorene S-Meter, nur umgekehrt: dort behauptete die Anzeige etwas
  // Falsches, hier laesst sie etwas Richtiges weg.
  //
  // Seit dem Mikrofon-PTT der SunSDR QRP kann das auch ohne Zutun am Pult
  // passieren: Taste am Mikrofon gedrueckt -> Longpath meldet `trx:0,true`
  // -> hier steht es.
  //
  // Die Zeile sitzt dort, wo sonst "SENDEN / NUR IN DER APP" steht: gleiche
  // Geometrie, gleicher Platz, nur in Messing. Kein Rot — Rot bleibt der
  // Warnung, und Senden ist keine Warnung, sondern ein Zustand.
  //
  // Was hier bewusst NICHT passiert: das S-Meter wird nicht geleert. Ob
  // Longpath waehrend des Sendens weiter echte Empfangswerte meldet, ist
  // nicht geprueft — und das zu pruefen hiesse senden. Ungeprueft etwas
  // ausblenden waere genauso geraten wie es ungeprueft stehenzulassen.
  // `sendetGerade` ist weiter oben in derselben Runde schon bestimmt.
  const txEl = $('tx');
  if (sendetGerade !== state.sendetGezeigt) {
    state.sendetGezeigt = sendetGerade;
    txEl.classList.toggle('sendet', sendetGerade);
    txEl.innerHTML = sendetGerade
      ? (link.st.tune ? 'STATION STIMMT AB <small>EMPFÄNGER STUMM</small>'
                      : 'STATION SENDET <small>EMPFÄNGER STUMM</small>')
      : (SENDEN_FREIGABE ? 'SENDEN <small>HALTEN</small>'
                         : 'SENDEN <small>NUR IN DER APP</small>');
  }
  requestAnimationFrame(schleife);
}
requestAnimationFrame(schleife);

zeichneKopf();
zeichneBedienung();


// ── Die Halteleiste ────────────────────────────────────────────────────────
//
// Entwurf 1, gewaehlt am 2026-10-04: gedrueckt halten nimmt auf, loslassen
// hoert auf. Der Finger ist die Sicherung.
//
// **Sie tastet nicht.** Hier steht kein `trx:` und kein `tune:`, und das
// bleibt so, bis der Betreiber es ausdruecklich freigibt und die Dummy-Last
// dranhaengt. Was sie tut: Mikrofon aufnehmen, TCI-Rahmen bauen, abschicken.
// Longpath verwirft sie, solange dieser Client nicht tastet
// (`m_txAudioActiveClient` in TciServer.cpp), und zaehlt sie als verworfen —
// genau das ist der Beleg, dass die Kette steht, ohne dass ein Watt auf die
// Antenne geht.
//
// Nutzen schon heute: der Pegelbalken. Ohne ihn weiss am Telefon niemand, ob
// das Mikrofon ueberhaupt etwas hoert, und das ist die erste Frage.
// Die SENDEN-Taste braucht das Mikrofon (2026-12-01): an der Flex-Bruecke
// kommt der Sendeton vom Telefon, nicht vom Mac. Ohne Ton loest die Bruecke
// nach kurzer Zeit wieder ("kein ton vom telefon"). Die Halteleiste unten
// fuellt diese beiden Griffe.
const mikFuerSenden = { an: () => {}, aus: () => {} };
{
  const reihe   = $('mikrow');
  const taste   = $('mikhalt');
  const balken  = $('pegelbalken');
  const spitzeE = $('pegelspitze');
  const meldung = $('mikmeldung');

  const mik = new Mikrofon((rahmen) => {
    // Rohe Rahmen gehen am Textkanal vorbei direkt auf den Socket — `send()`
    // haengt ein Semikolon an und ist nur fuer Befehle.
    if (link.ws && link.ws.readyState === 1) { link.bytesAus += rahmen.byteLength || rahmen.length || 0; link.ws.send(rahmen); }
  });

  // Erst sagen, DASS es nicht geht, dann eine Taste anbieten. Eine Taste,
  // die beim Druecken nichts tut und nichts erklaert, ist schlimmer als
  // keine. Ueber `http` gibt es `navigator.mediaDevices` gar nicht; dagegen
  // hilft nur ein Zertifikat (handfunke/tls-einrichten.sh).
  // Wo es kein Mikrofon GEBEN kann, steht auch keine Taste dafuer.
  //
  // Erst stand hier eine abgeblendete Taste mit einer Warnung darunter. Das
  // war gut gemeint und im Alltag falsch: ueber `http` — also genau dort, wo
  // das Telefon die Seite holt — kann sie NIE etwas tun. Eine dauerhaft tote
  // Taste im besten Daumenbereich sieht aus wie ein Defekt und nimmt Platz
  // fuer etwas, das dort nicht geht. Dieselbe Ueberlegung wie bei den beiden
  // Sendetasten, die zu einer ruhigen Zeile geschrumpft sind.
  //
  // Der Grund bleibt lesbar — aber als eine Zeile, nicht als Bedienelement,
  // das zum Druecken einlaedt.
  const moeglich = mikrofonMoeglich();
  reihe.hidden = false;
  if (!moeglich) {
    taste.hidden = true;
    balken.parentElement.hidden = true;
    meldung.className = 'mikmeldung warn';
    meldung.textContent = window.isSecureContext === false
      ? 'MIKROFON BRAUCHT EIN ZERTIFIKAT (HTTPS)'
      : 'DIESES GERÄT GIBT KEIN MIKROFON HER';
  }

  let haelt = false;
  let spitzeHalten = 0;

  const anfangen = async (ev) => {
    if (ev) { ev.preventDefault(); }
    if (haelt || !moeglich) { return; }
    haelt = true;
    taste.classList.add('haelt');
    meldung.className = 'mikmeldung';
    meldung.textContent = 'NIMMT AUF …';
    if (!await mik.start()) {
      haelt = false;
      taste.classList.remove('haelt');
      meldung.className = 'mikmeldung warn';
      meldung.textContent = (mik.fehler || 'MIKROFON GING NICHT').toUpperCase();
      return;
    }
    // Zwischen Druck und Antwort kann der Finger laengst wieder weg sein —
    // getUserMedia fragt beim ersten Mal nach Erlaubnis und braucht dann
    // Sekunden. Dann sofort wieder aufhoeren, statt stumm weiterzulaufen.
    if (!haelt) { mik.stop(); }
  };

  const aufhoeren = () => {
    if (!haelt) { return; }
    haelt = false;
    taste.classList.remove('haelt');
    mik.stop();
    balken.style.width = '0%';
    spitzeE.style.left = '0%';
    spitzeHalten = 0;
    meldung.textContent = mik.strecke
      ? `${mik.strecke.rahmen} RAHMEN GESCHICKT`
      : '';
  };

  // Der Server sagt seit dem 2026-10-04, WARUM er einen Sendewunsch
  // ablehnt. Die Halteleiste tastet noch nicht, aber sobald sie es tut,
  // steht hier der Grund statt eines stummen Nichts — und bis dahin fängt
  // die Zeile jede Ablehnung ab, die aus einer anderen Ecke käme.
  link.addEventListener('txfehler', (e) => {
    const grund = (e.detail && e.detail.text) || 'abgelehnt';
    meldung.className = 'mikmeldung warn';
    meldung.textContent = ('SENDEN ABGELEHNT — ' + grund).toUpperCase();
  });

  mikFuerSenden.an = () => { anfangen(null); };
  mikFuerSenden.aus = aufhoeren;

  taste.addEventListener('pointerdown', anfangen);
  taste.addEventListener('pointerup', aufhoeren);
  taste.addEventListener('pointercancel', aufhoeren);
  taste.addEventListener('pointerleave', aufhoeren);
  // Faellt das Fenster in den Hintergrund, ist niemand mehr da, der
  // loslaesst. Ein Mikrofon, das im Hintergrund weiterlaeuft, waere auf
  // einer Fernbedienung das Letzte, was jemand erwartet.
  document.addEventListener('visibilitychange', () => {
    if (document.hidden) { aufhoeren(); }
  });

  // Der Balken laeuft in eigener Taktung, nicht je Tonblock: 50 Bilder je
  // Sekunde zu zeichnen kostet mehr als es zeigt.
  setInterval(() => {
    if (!haelt || !mik.strecke) { return; }
    const sp = mik.strecke.spitzeAblesen();
    const eff = mik.strecke.effektiv;
    // dB-Skala wie ein Aussteuerungsmesser (02.12.2026): -60..0 dBFS ueber
    // die ganze Breite. Linear sah normale Sprache (-30 dBFS) fast leer aus.
    const db = (x) => (x > 0 ? 20 * Math.log10(x) : -120);
    const lage = (x) => Math.max(0, Math.min(1, (db(x) + 60) / 60));
    balken.style.width = (lage(eff) * 100).toFixed(0) + '%';
    spitzeHalten = Math.max(spitzeHalten * 0.93, sp);
    spitzeE.style.left = Math.min(99, lage(spitzeHalten) * 100).toFixed(0) + '%';
    const spDb = Math.round(db(spitzeHalten));
    meldung.textContent = sp >= 0.99 ? 'ÜBERSTEUERT — LEISER SPRECHEN'
      : `NIMMT AUF … SPITZE ${spDb > -100 ? spDb : '–'} dBFS`;
    meldung.className = sp >= 0.99 ? 'mikmeldung warn' : 'mikmeldung';
  }, 100);
}


// ── Die Haltetasten: SENDEN und TUNE ───────────────────────────────────────
//
// Entwurf 1 (Haltetaste), gewaehlt 2026-10-04: Druecken tastet, Loslassen
// loest. Es gibt keinen Sendezustand ohne Finger. Die Logik steht in
// sendetaste.js und ist dort geprueft (pruefe-sendetaste.mjs); hier nur
// die Verdrahtung. Seit 2026-12-01 startet SENDEN auch das Mikrofon des
// Telefons (Flex-Bruecke: der Sendeton kommt von hier).
//
// Ohne SENDEN_FREIGABE passiert hier NICHTS: die Entsicherung bleibt
// verborgen, beide Tasten behalten `.locked` (pointer-events:none).
{
  const tx = $('tx'), tune = $('tune'), sicher = $('txsicher');
  const taste = new Sendetasten({
    freigegeben: SENDEN_FREIGABE,
    sende: (cmd) => { if (link.ws && link.ws.readyState === 1) { link.send(cmd); return true; }
                      return false; },
  });
  const jetzt = () => performance.now();

  const zeigen = () => {
    const scharf = taste.entsichert(jetzt());
    sicher.classList.toggle('scharf', scharf);
    sicher.textContent = scharf ? 'SCHARF' : 'ENTSICHERN';
    for (const el of [tx, tune]) { el.classList.toggle('locked', !scharf); }
    const h = taste.halten;
    tx.classList.toggle('haelt', !!h && h.art === SENDEN);
    tune.classList.toggle('haelt', !!h && h.art === TUNE);
  };

  const loesen = () => { taste.loslassen(jetzt()); mikFuerSenden.aus(); zeigen(); };

  if (taste.moeglich) {
    sicher.hidden = false;
    tx.innerHTML = 'SENDEN <small>HALTEN</small>';
    tune.innerHTML = 'TUNE <small>HALTEN</small>';
    sicher.addEventListener('click', () => {
      if (taste.entsichert(jetzt())) { taste.verriegeln(); } else { taste.entsichern(jetzt()); }
      zeigen();
    });

    const halten = (el, art) => {
      el.addEventListener('pointerdown', (ev) => {
        ev.preventDefault();
        try { el.setPointerCapture(ev.pointerId); } catch (_) { /* egal */ }
        // Mikrofon ZUERST und noch im Fingertipp: getUserMedia braucht auf
        // iOS die Berechtigung des Tippens.
        if (art === SENDEN && taste.entsichert(jetzt())) { mikFuerSenden.an(); }
        taste.druecken(art, state.trx, jetzt());
        zeigen();
      });
      // Jeder Weg, auf dem der Finger weg ist, loest.
      for (const t of ['pointerup', 'pointercancel', 'lostpointercapture', 'contextmenu']) {
        el.addEventListener(t, (ev) => { ev.preventDefault(); loesen(); });
      }
    };
    halten(tx, SENDEN);
    halten(tune, TUNE);

    // Niemand mehr da, der loslassen koennte: Hintergrund, Sperren, Wegwischen.
    document.addEventListener('visibilitychange', () => { if (document.hidden) { loesen(); } });
    window.addEventListener('pagehide', loesen);
    window.addEventListener('blur', loesen);
    // Leitung weg -> verriegeln. Der Server loest selbst beim Trennen.
    link.addEventListener('state', () => {
      if (!(link.ws && link.ws.readyState === 1)) { taste.verbindungWeg(); zeigen(); }
    });
    // Lehnt der Server ab, wird geloest und der Grund gesagt.
    link.addEventListener('txfehler', (e) => {
      taste.loslassen(0); taste.verriegeln(); mikFuerSenden.aus(); zeigen();
      const m = $('mikmeldung');
      if (m) { m.className = 'mikmeldung warn';
               m.textContent = 'SENDEN ABGELEHNT \u2014 ' + ablehnText(e.detail && e.detail.text); }
    });
    // TUNE ist ein Traeger: die Flex-Bruecke laesst los, wenn sich das
    // Telefon 2,5 s nicht meldet. Solange der Finger drauf ist, jede Sekunde
    // erneut `tune:…,true` (02.12.2026).
    setInterval(() => {
      if (taste.takt(jetzt())) { zeigen(); }
      taste.herzschlag(jetzt());
    }, 250);
  }
}


// ── Abstimmschritt und RIT/XIT (2026-11-25) ─────────────────────────────────
//
// Wie die Spalte „Combined" am Mac (RxApplet Control 15/16): RIT und XIT je
// eine Zeile [RIT] [0] [<] Versatz [>]. Die Pfeile schieben um den gewaehlten
// Abstimmschritt, geklemmt auf +/-10000 Hz wie dort. Ein, aus und Wert kommen
// NUR vom Server (Init-Burst und Gegenmeldung); die Seite schaltet nichts
// lokal um, damit sie nie etwas anderes zeigt, als Longpath tut.
const SCHRITTE = [[10, '10 Hz'], [100, '100 Hz'], [1000, '1 kHz']];
// Der Rest hinter „…" am Notebook, wie CommandBar::buildStepGroup (m_allSteps).
const SCHRITTE_MEHR = [[50, '50 Hz'], [500, '500 Hz'], [5000, '5 kHz'], [9000, '9 kHz'], [10000, '10 kHz']];
const SCHRITTE_ALLE = SCHRITTE.concat(SCHRITTE_MEHR);
const schrittText = (hz) => (SCHRITTE_ALLE.find(([h]) => h === hz) || [0, hz + ' Hz'])[1];
function schrittSetzen(hz) {
  kFeinHz = hz;
  try { localStorage.setItem('handfunke.schritt', String(hz)); } catch (e) {}
  // Wie am Mac: ein Schritt aus dem „…" tritt an die dritte Stelle.
  const pillen = [...$('schritte').querySelectorAll('.chip[data-hz]')];
  if (pillen.length && !pillen.some((c) => Number(c.dataset.hz) === hz)) {
    const letzte = pillen[pillen.length - 1];
    letzte.dataset.hz = String(hz); letzte.textContent = schrittText(hz);
  }
  $('schritte').querySelectorAll('.chip').forEach((c) =>
    c.classList.toggle('on', Number(c.dataset.hz) === hz));
  const sp = document.querySelector('.feinschritt span');
  if (sp) { sp.textContent = schrittText(hz); }
  $('feinAb').setAttribute('aria-label', schrittText(hz) + ' tiefer');
  $('feinAuf').setAttribute('aria-label', schrittText(hz) + ' hoeher');
}
for (const [hz, t] of SCHRITTE) {
  const c = document.createElement('button');
  c.type = 'button'; c.className = 'chip'; c.textContent = t; c.dataset.hz = String(hz);
  c.addEventListener('click', () => schrittSetzen(Number(c.dataset.hz)));
  $('schritte').appendChild(c);
}
// „…" (nur am Notebook sichtbar, stil.css): alle Schritte als Menü.
{
  const c = document.createElement('button');
  c.type = 'button'; c.className = 'chip mehrSchritt'; c.textContent = '…';
  c.setAttribute('aria-label', 'Weitere Schritte');
  c.addEventListener('click', (e) => {
    e.stopPropagation();
    pillenMenue(c, 'schritte', SCHRITTE_ALLE.map(([hz, t]) => [t, () => schrittSetzen(hz)]));
  });
  $('schritte').appendChild(c);
}
// LOCK sitzt bei den Schritten: beides regelt, wie die Frequenz sich
// bewegen darf. Umschalten nur ueber den Server; die Pille folgt `lock:`.
{
  const c = document.createElement('button');
  c.type = 'button'; c.className = 'chip sperre'; c.id = 'sperre'; c.textContent = 'LOCK';
  c.setAttribute('aria-label', 'Frequenz sperren');
  c.addEventListener('click', () => {
    if (!link.ready) { return; }
    link.send(`lock:${state.trx},${vfoGesperrt() ? 'false' : 'true'}`);
  });
  $('schritte').appendChild(c);
  link.addEventListener('state', sperreZeigen);
  sperreZeigen();
}
{
  let gemerkt = 100;
  try { gemerkt = Number(localStorage.getItem('handfunke.schritt')) || 100; } catch (e) {}
  schrittSetzen(SCHRITTE_ALLE.some(([h]) => h === gemerkt) ? gemerkt : 100);
}

const VERSATZ_MAX = 10000;   // RxApplet.cpp: std::clamp(..., -10000, 10000)
function versatzText(hz) {
  if (hz === null || hz === undefined) { return '—'; }
  return (hz > 0 ? '+' : hz < 0 ? '\u2212' : '\u00b1') + Math.abs(hz) + ' Hz';
}
for (const art of ['rit', 'xit']) {
  const hzVon = () => link.st[art + 'Hz'][state.trx];
  const schieben = (d) => {
    const v = hzVon() || 0;
    const neu = Math.max(-VERSATZ_MAX, Math.min(VERSATZ_MAX, v + d));
    if (neu !== v) { link.send(`${art}_offset:${state.trx},${neu}`); }
  };
  $(art + 'An').addEventListener('click', () => {
    const an = link.st[art][state.trx];
    if (an === null) { return; }          // Zustand unbekannt: nicht raten
    link.send(`${art}_enable:${state.trx},${an ? 'false' : 'true'}`);
  });
  $(art + 'Null').addEventListener('click', () => link.send(`${art}_offset:${state.trx},0`));
  $(art + 'Ab').addEventListener('click', () => schieben(-kFeinHz));
  $(art + 'Auf').addEventListener('click', () => schieben(+kFeinHz));
}
function zeichneVersatz() {
  for (const art of ['rit', 'xit']) {
    const an = link.st[art][state.trx];
    const hz = link.st[art + 'Hz'][state.trx];
    $(art + 'An').classList.toggle('on', an === true);
    const w = $(art + 'Wert');
    const t = versatzText(hz);
    if (w.textContent !== t) { w.textContent = t; }
    w.classList.toggle('an', an === true);
  }
}
link.addEventListener('state', zeichneVersatz);
zeichneVersatz();

// Desktop-Layout ab ca. 900 px Breite (desktop.js); darunter bleibt es bei
// „Ein Schirm". Dieselben Elemente, anderes Raster.
// ── Regler-Blatt: SQL-Schwelle und AGC-T (2026-11-30) ──────────────────────
//
// Bis hierher zeigte die App beide Werte nur an. Longpath nimmt sie ueber
// TCI an (TciProtocol::handleSqlLevelCommand / handleAgcGainCommand), mit
// den Grenzen aus Thetis TCIServer.cs: sql_level -140..0 dB, agc_gain
// -20..120. Geschickt wird waehrend des Ziehens, hoechstens alle 100 ms,
// und der Endwert beim Loslassen; angezeigt wird, was Longpath meldet.
const REGLER = {
  sql: { titel: 'SQL', min: -140, max: 0, einheit: ' dB',
         lesen: () => link.st.sqlDb[state.trx],
         senden: (v) => link.send(`sql_level:${state.trx},${v}`) },
  agc: { titel: 'AGC T', min: -20, max: 120, einheit: '',
         lesen: () => link.st.agcGain[state.trx],
         senden: (v) => link.send(`agc_gain:${state.trx},${v}`) },
  // L/R (2026-12-03): TciProtocol::handleRxBalanceCommand, -40..40, beide
  // Kanaele der Scheibe wie Longpaths eigene Meldung.
  bal: { titel: 'L/R', min: -40, max: 40, einheit: '',
         lesen: () => link.st.balance[state.trx],
         senden: (v) => { link.send(`rx_balance:${state.trx},0,${v}`); link.send(`rx_balance:${state.trx},1,${v}`); } },
};
// An der Flex (2026-11-30): sql_level und agc_gain sind dort die Regler der
// Flex selbst, squelch_level und agc_threshold, je 0..100 -- keine dB (so
// reicht sie auch AetherSDR durch). Erkannt an der Geraetemeldung.
const istFlex = () => /^FLEX/i.test(link.st.device || '');
function reglerBereich(art) {
  const r = REGLER[art];
  // AGC-T wie am Mac (2026-12-08): meldet Longpath die Schwelle (rx_fuss_ist
  // Feld 7), zeigt und setzt die App SIE (-160..0, `agc_t:`) -- agc_gain ist
  // der WDSP-Top und wirkt am Flex nicht. Die Bruecke kennt das nicht.
  if (art === 'agc' && Number.isFinite(link.st.agcT)) {
    return { ...r, min: -160, max: 0, einheit: '', lesen: () => link.st.agcT,
             senden: (v) => link.send(`agc_t:${state.trx},${v}`) };
  }
  return (istFlex() && art !== 'bal') ? { ...r, min: 0, max: 100, einheit: '' } : r;
}
let reglerArt = null, reglerZuletzt = 0, reglerWartet = null;
function reglerText(v) { return String(Math.round(v)).replace('-', '\u2212') + reglerBereich(reglerArt).einheit; }
function reglerSenden(v, endgueltig) {
  const r = reglerBereich(reglerArt);
  v = Math.max(r.min, Math.min(r.max, Math.round(v)));
  $('reglerSchieber').value = v;
  $('reglerWert').textContent = reglerText(v);
  clearTimeout(reglerWartet);
  const jetzt = performance.now();
  if (endgueltig || jetzt - reglerZuletzt >= 100) { reglerZuletzt = jetzt; r.senden(v); }
  else { reglerWartet = setTimeout(() => { reglerZuletzt = performance.now(); r.senden(v); }, 100); }
}
function reglerOeffnen(art) {
  // Frisch fragen: der Wert kann am Mac verstellt worden sein (die breite
  // Ansicht fragt laufend, die schmale nicht). Ein aelteres Longpath und
  // die Bruecke schweigen dazu.
  if (art === 'agc' && link.ready) { link.send(`rx_fuss:${state.trx};`); }
  const r = reglerBereich(art);
  const v = r.lesen();
  if (v === null || v === undefined) { return; }   // Longpath hat noch nichts gemeldet
  reglerArt = art;
  $('reglerTitel').textContent = r.titel;
  const sch = $('reglerSchieber');
  sch.min = r.min; sch.max = r.max; sch.value = Math.round(v);
  $('reglerWert').textContent = reglerText(v);
  $('regler').classList.add('an');
}
function reglerZu() { $('regler').classList.remove('an'); reglerArt = null; }
$('reglerSchieber').addEventListener('input', (e) => reglerSenden(+e.target.value, false));
$('reglerSchieber').addEventListener('change', (e) => reglerSenden(+e.target.value, true));
$('reglerAb').addEventListener('click', () => reglerSenden(+$('reglerSchieber').value - 1, true));
$('reglerAuf').addEventListener('click', () => reglerSenden(+$('reglerSchieber').value + 1, true));
$('reglerOk').addEventListener('click', reglerZu);
$('regler').addEventListener('click', (e) => { if (e.target === $('regler')) { reglerZu(); } });
$('agcWert').classList.add('stellbar');
$('agcWert').addEventListener('click', () => reglerOeffnen('agc'));
// Lang druecken (500 ms) oder Rechtsklick; der anschliessende Klick schaltet
// dann NICHT um (dataset.lang).
function langDruecken(el, tun) {
  let uhr = null;
  el.addEventListener('pointerdown', () => {
    uhr = setTimeout(() => { el.dataset.lang = '1'; tun(); }, 500);
  });
  for (const ev of ['pointerup', 'pointerleave', 'pointercancel']) {
    el.addEventListener(ev, () => clearTimeout(uhr));
  }
  el.addEventListener('contextmenu', (e) => { e.preventDefault(); clearTimeout(uhr); tun(); });
}

// S-Meter-Optionen (⚙ im S-Meter-Kopf, Runde 24): Spitzenhaltung wie
// InstrumentApplet „Peak hold". Der Zeiger entsteht erst weiter unten;
// bis dahin merkt sich sOptAnwenden nur die Werte.
const sOpt = (() => {
  const g = { zeigen: true, halten: 3000 };
  try { return Object.assign(g, JSON.parse(localStorage.getItem('handfunke.smeter') || '{}')); } catch (e) { return g; }
})();
let sOptAnwenden = () => {}, sOptZurueck = () => {};
function sOptSetzen(k, v) {
  if (!(k in sOpt)) { return; }
  sOpt[k] = v;
  try { localStorage.setItem('handfunke.smeter', JSON.stringify(sOpt)); } catch (e) {}
  sOptAnwenden();
}
// Dasselbe fuer das SWR-Instrument (Runde 87): am Mac traegt jedes
// InstrumentApplet seine eigene Spitzenhaltung (forEachInstrument wirkt
// nur im eigenen Applet), also ein eigener Speicher.
const wOpt = (() => {
  const g = { zeigen: true, halten: 3000 };
  try { return Object.assign(g, JSON.parse(localStorage.getItem('handfunke.swrmeter') || '{}')); } catch (e) { return g; }
})();
let wOptAnwenden = () => {}, wOptZurueck = () => {};
function wOptSetzen(k, v) {
  if (!(k in wOpt)) { return; }
  wOpt[k] = v;
  try { localStorage.setItem('handfunke.swrmeter', JSON.stringify(wOpt)); } catch (e) {}
  wOptAnwenden();
}
// ── Bandwidth Filter am Notebook (Runde 81) ─────────────────────────────────
// Wie BandwidthFilterApplet am Mac: die Kanten als Versatz zum VFO,
// vorzeichenrichtig (LSB negativ wie SliceModel::filterLow/High). Meldet
// der Server sie bei LSB positiv, wird gespiegelt -- und beim Setzen
// zurueckgespiegelt, damit der Draht dieselbe Sprache spricht wie die
// Filterpillen. Der Ausschnitt kommt aus derselben Kurve wie der
// Panadapter (specServer), linear zwischen den Stuetzstellen.
function bwLesen() {
  const trx = state.trx, st = link.st;
  const f = (st.filter && st.filter[trx]) || [];
  const m = ((st.mode && st.mode[trx]) || '').toLowerCase();
  const vfo = st.vfo && st.vfo[trx] ? st.vfo[trx][0] : 0;
  let lo = f[0], hi = f[1], gespiegelt = false;
  if (!Number.isFinite(lo) || !Number.isFinite(hi)) { return { trx, vfo, mode: m, art: modeArt(m), lo: null, hi: null, gespiegelt }; }
  if (lo > hi) { const t = lo; lo = hi; hi = t; }
  const unten = m === 'lsb' || m === 'cwl' || m === 'digl';
  if (unten && lo >= 0 && hi > 0) { const a = -hi; hi = -lo; lo = a; gespiegelt = true; }
  return { trx, vfo, mode: m, art: modeArt(m), lo, hi, gespiegelt };
}
function bwSetzen(lo, hi) {
  const b = bwLesen();
  lo = Math.round(lo); hi = Math.round(hi);
  if (hi <= lo) { return; }
  if (b.gespiegelt) { const a = -hi; hi = -lo; lo = a; }
  link.send(`rx_filter_band:${b.trx},${lo},${hi}`);
}
function bwAusschnitt(vonHz, bisHz, punkte) {
  const mitte = link.st.dds ? link.st.dds[state.trx] : 0, spanne = bildSpanneHz(0), M = specServer.length;
  if (!mitte || !(spanne > 0) || M < 8 || punkte < 2) { return null; }
  const binHz = spanne / M, unten = mitte - spanne / 2;
  const aus = new Float32Array(punkte);
  for (let i = 0; i < punkte; i++) {
    const f = vonHz + (bisHz - vonHz) * i / (punkte - 1);
    const x = (f - unten) / binHz - 0.5;
    if (x < 0 || x > M - 1) { return null; }   // ausserhalb des Bildes: keine erfundene Kurve
    const k = Math.floor(x), t = x - k;
    aus[i] = k + 1 < M ? specServer[k] * (1 - t) + specServer[k + 1] * t : specServer[k];
  }
  return aus;
}

desktopStarten({ link, $, empfaenger: () => state.trx, schrittHz: () => kFeinHz, logHolen: logListeHolen,
  sMeter: { lesen: () => Object.assign({}, sOpt), setzen: sOptSetzen, zuruecksetzen: () => sOptZurueck() },
  swrMeter: { lesen: () => Object.assign({}, wOpt), setzen: wOptSetzen, zuruecksetzen: () => wOptZurueck() },
  anzeige: { lesen: () => Object.assign({}, anzeigeOpt), setzen: anzeigeSetzen, grund: ANZEIGE_GRUND, schemen: Object.keys(SCHEMEN), msJeZeile: msJeWfZeile, durchlass: DURCHLASS_SCHEMEN },
  spots: () => alleSpots(), spotWaehlen: (hz) => { vfoSenden(hz); spotsBaldHolen(); },
  spotMenue: (z, x, y) => spotMenueZeigen(z, x, y, true),
  // SQL und AGC-T als Schieber im Combined (2026-12-03): dieselben Grenzen
  // und Befehle wie das Reglerblatt -- erst beim Aufruf gelesen.
  regler: (art) => reglerBereich(art),
  // Lautstaerke am Geraet (AF) auch in der Kopfzeile, wie der Hauptausgang
  // am Mac (2026-12-03): EIN Wert, zwei Anzeigen.
  af: { lesen: () => state.afPct, setzen: afSetzen },
  bw: { lesen: bwLesen, setzen: bwSetzen, ausschnitt: bwAusschnitt } });

// ── Mac-Look: Zeigerinstrument, Rotorzeile, ON AIR ──────────────────────────
// Die Zahlen schreibt weiter die Schleife oben nach #smeter/#sbar/#rotorGrad;
// hier werden sie nur in das neue Instrument uebersetzt. Kein zweiter Weg zu
// den Messwerten, damit beide Anzeigen nie auseinanderlaufen.
{
  // Zeigerinstrumente nach Longpath (instrument.js): S-Meter und SWR.
  const zeigerS = zeigerBauen($('gaugeSvg'), SIG_KLEIN, 's');
  zeigerS(null);
  sOptAnwenden = () => { zeigerS.halten(sOpt.halten); zeigerS.zeigen(sOpt.zeigen); };
  sOptZurueck = () => zeigerS.zuruecksetzen();
  sOptAnwenden();
  const rotorFeld = $('rotorFeld');
  $('rotorKopf').addEventListener('click', () => {
    const offen = rotorFeld.classList.toggle('offen');
    $('rotorChev').textContent = offen ? '▾' : '▸';
  });
  setInterval(() => {
    const t = ($('smeter').textContent || '—').split('·');
    $('sval').textContent = (t[0] || '—').trim();
    $('sdb').textContent = (t[1] || '').trim();
    $('sval').title = (t[1] || '').trim();
    const w = parseFloat($('sbar').style.width) || 0;
    const dbmS = (link.ready && link.st.vfo[state.trx] && link.st.vfo[state.trx][0]) ? link.st.smeter[state.trx] : null;
    zeigerS(dbmS === null || dbmS === undefined ? null : sEinheiten(dbmS), funkAus());
    // Dasselbe in der Frequenzzeile (aktualisiereAnzeigeSMeter): Text wie
    // sigFormat, Balken nach signalFraction (S9 bei 0,66), dBm daneben.
    {
      const gem = dbmS !== null && dbmS !== undefined && Number.isFinite(dbmS);
      const su = gem ? sEinheiten(dbmS) : 0;
      const fr = !gem ? 0 : Math.max(0, Math.min(1, su <= 9 ? su / 9 * 0.66 : 0.66 + (su - 9) / 6 * 0.34));
      const tx = gem ? sText(su) : '—', farbe = gem ? '#d8a55f' : '#6b5630';
      if ($('panSW').textContent !== tx) { $('panSW').textContent = tx; }
      $('panSW').style.color = farbe;
      $('panSB').style.width = (fr * 100).toFixed(1) + '%';
      const dt = gem ? Math.round(dbmS) + ' dBm' : '';
      if ($('panSDbm').textContent !== dt) { $('panSDbm').textContent = dt; }
    }
    // Fusszeile wie InstrumentFooter am Mac: „PK S9+10" (gehaltene Spitze).
    const pkS = zeigerS.spitze();
    const pkSt = 'PK ' + (pkS === null ? '—' : sText(pkS));
    if ($('sPkLim').textContent !== pkSt) { $('sPkLim').textContent = pkSt; }
    pkRaum('sPkLim', 'sval');
    for (const id of ['sval', 'swrWert', 'rotorGradK']) {
      const e = $(id); if (e) { e.classList.toggle('aus', !e.textContent.trim() || e.textContent.trim() === '—'); }
    }
    $('rotorKopfGrad').textContent = ($('rotorGrad').textContent || '').trim();
    $('onAir').classList.toggle('an', !!(link.ready && (link.st.mox || link.st.tune)));
  }, 250);
}


// ── Instrumentenzeile: SWR und Kompass (2026-11-22) ─────────────────────────
// SWR kommt aus `tx_sensors` (Feld 4) und existiert nur WAEHREND des Sendens:
// Longpath schickt die Zeilen nur bei getastetem Sender. Sonst „—", nie eine
// erfundene Zahl, und auch kein stehengebliebener Wert vom letzten Senden.
{
  const zeigerW = zeigerBauen($('swrSvg'), SWR_KLEIN, 'w');
  wOptAnwenden = () => { zeigerW.halten(wOpt.halten); zeigerW.zeigen(wOpt.zeigen); };
  wOptZurueck = () => zeigerW.zuruecksetzen();
  wOptAnwenden();
  zeigerW(null);
  setInterval(() => {
    const v = link.st.txSwr;
    const sendet = link.ready && (link.st.mox || link.st.tune);
    const frisch = performance.now() - (link.st.txSensorZeit || 0) < 1500;
    if (sendet && frisch && v !== null && v >= 1) {
      // Unter 3 W misst der Koppler der Flex vor allem sein Rauschen
      // (02.12.2026: 1 W TUNE -> 1,0..4,7, auch in Longpath ~4,3).
      const klein = link.st.txPower !== null && link.st.txPower < 3;
      $('swrWert').textContent = v.toFixed(2) + (klein ? ' ~' : '');   // „1.00“ wie am Mac
      $('swrWert').title = klein ? 'bei kleiner Leistung ungenau' : '';
      zeigerW(Math.min(v, 3));
    } else {
      $('swrWert').textContent = '—';
      zeigerW(null, funkAus());
    }
    // Dasselbe SWR in der Frequenzzeile (PanadapterApplet::aktualisiereAnzeigeSwr):
    // ohne Messung „—" in kAmberDim, sonst Gruen, ab der Schwelle 2,5
    // kAmberText mit „!"; der Balken nach der Skala (1..3).
    {
      const gemessen = sendet && frisch && v !== null && v >= 1;
      const warn = gemessen && v >= 2.5;
      const farbe = !gemessen ? '#6b5630' : warn ? '#d8a55f' : '#6fa384';
      const t = gemessen ? v.toFixed(2) : '—';
      if ($('panSwrW').textContent !== t) { $('panSwrW').textContent = t; }
      $('panSwrW').style.color = farbe;
      $('panSwrB').style.background = farbe;
      $('panSwrB').style.width = gemessen ? (Math.min(1, Math.max(0, (v - 1) / 2)) * 100).toFixed(1) + '%' : '0';
      $('panSwrX').textContent = warn ? '!' : '';
    }
    // „PK 1.4 · LIM 2.5" wie am Mac; LIM ist eine Eigenschaft der Skala und
    // bleibt auch ohne Messung stehen (NeedleInstrument::refreshFooter).
    const pkW = zeigerW.spitze();
    const pkWt = 'PK ' + (pkW === null ? '—' : pkW.toFixed(2)) + ' · LIM 2.50';
    if ($('swrPkLim').textContent !== pkWt) { $('swrPkLim').textContent = pkWt; }
    pkRaum('swrPkLim', 'swrWert');
    // Leistung daneben, nach derselben Regel: nur beim Senden und nur frisch.
    const p = link.st.txPower;
    const pw = (sendet && frisch && p !== null && p >= 0)
      ? (p < 10 ? p.toFixed(1) : String(Math.round(p))) + ' W' : '—';
    const pe = $('pwrWertI');
    if (pe.textContent !== pw) { pe.textContent = pw; }
    pe.classList.toggle('aus', pw === '—');
    // ALC nach derselben Regel, mit eigenem Zeitstempel: ein Longpath ohne
    // tx_alc schickt nie eine, und dann darf hier kein alter Wert stehen.
    const a = link.st.txAlc;
    const alcFrisch = performance.now() - (link.st.txAlcZeit || 0) < 1500;
    const aw = (sendet && alcFrisch && a !== null)
      ? (a > 0 ? '+' : a < 0 ? '\u2212' : '') + Math.abs(a).toFixed(1) + ' dB' : '—';
    const ae = $('alcWertI');
    if (ae.textContent !== aw) { ae.textContent = aw; }
    ae.classList.toggle('aus', aw === '—');
  }, 250);
  // Antippen des Kompasses oeffnet die Rotorsteuerung als Blatt
  // (2026-11-29); SCHLIESSEN, Esc oder ein Tipp auf den Kopf schliessen es.
  const rotorBlatt = (auf) => {
    const f = $('rotorFeld');
    if (f.classList.contains('offen') !== auf) { $('rotorKopf').click(); }
  };
  $('kompassBox').addEventListener('click', () => rotorBlatt(true));
  $('rotorZu').addEventListener('click', () => rotorBlatt(false));
  document.addEventListener('keydown', (e) => { if (e.key === 'Escape') { rotorBlatt(false); } });
}
