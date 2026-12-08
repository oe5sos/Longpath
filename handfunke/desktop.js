// Die drei Fassungen der App: Handy, Tablet, Notebook (2026-11-29).
//
// Martins Blaetter: docs/design/handfunke-entwuerfe/2026-11-21-desktop (das
// Raster) und 2026-11-29-drei-fassungen (Wahl: Tablet hochkant A, Tablet quer
// A, Notebook verbessert). Die Grenzen:
//
//   Handy     unter 700 px          „Ein Schirm", unveraendert
//   Tablet    700–1199 px hochkant  Ein Schirm, Felder zweispaltig
//             700–1199 px quer      zwei Spalten: Bild links, Bedienung rechts
//   Notebook  ab 1200 px            das Raster, dazu Spot-Liste
//   Handy quer  hoechstens 500 px hoch, quer: nur das Bild, ganzer Schirm
//             (2026-11-30, Betreiber: „bei querformat der ganze bildschirm,
//             sprich größerer panadapter“). Geht VOR Tablet: ein iPhone quer
//             ist 844 breit und fiel sonst in Tablet quer, mit dem Bild als
//             Streifen und der Bedienung rechts abgeschnitten.
//
// Hier wird NICHTS neu gebaut, nur umgestellt: dieselben Elemente (mit
// denselben Kennungen und Ereignishoerern) wandern an andere Plaetze und
// kehren beim Wechsel an ihren Platz zurueck. Neu sind nur Darstellungen,
// die gelesen und nie geschrieben werden: Log-Spiegel, Spot-Liste.

const TABLET = '(min-width: 700px)';
const NOTEBOOK = '(min-width: 1200px)';
const HOCH = '(orientation: portrait)';
const HANDY_QUER = '(orientation: landscape) and (max-height: 500px)';
let kopfGrad = null;   // gehaltene ganze Grad fuer „FLEX 20°C" im Kopf
let netzPingZeit = 0;  // letzter ping fuer die Laufzeit in der Kopfzeile

export function desktopStarten({ link, $, empfaenger = () => 0, schrittHz, logHolen, spots, spotWaehlen, spotMenue, regler, af, anzeige, sMeter, swrMeter, bw }) {
  const mqT = window.matchMedia(TABLET), mqN = window.matchMedia(NOTEBOOK), mqH = window.matchMedia(HOCH);
  const mqQ = window.matchMedia(HANDY_QUER);
  const platz = new Map();           // Element -> Platzhalter (Rueckweg)
  let modus = 'handy';
  let gebaut = [];                   // neu angelegte Huellen, beim Aufraeumen weg
  let logZeilen = null, fbText = null, spotKoerper = null;
  let logWahl = '';    // gewaehlte Zeile der Log-Tabelle (Runde 64)
  let spotWahl = '';   // gewaehlte Zeile der Spot List (Runde 62), Ruf@Hz
  let spotAbrufMs = Date.now();   // Zeitpunkt des letzten Spot-Abrufs (spotsende)
  link.addEventListener('spotsende', () => { spotAbrufMs = Date.now(); });

  const mk = (html) => {
    const d = document.createElement('div');
    d.innerHTML = html.trim();
    return d.firstElementChild;
  };
  // ── ⚙ Anzeige-Optionen (Runde 24, 2026-12-03) ───────────────────────────
  // Wie das Display-Flyout am Mac (SpectrumOverlayPanel::buildDisplayFlyout):
  // dunkle Tafel rgba(15,15,26,.86), Rand #304050, Radius 6; Spalten
  // Beschriftung (#8090a0, 11 px) · Regler · Zahl (#c8d8e8); Schieber-Rille
  // 4 px #203040, Griff 10 px #4a7ba8. Klick daneben oder Esc schliesst.
  // Gemeinsame Klapptafel: Auf/Zu, Esc, Klick daneben, Lage unter dem Knopf
  // (fest am Fenster, damit kein Panel sie abschneidet). `quelle` liefert
  // lesen()/setzen(k, v); `fuellen(h)` baut die Zeilen mit den Helfern.
  function klappTafel(knopf, quelle, fuellen, id, binden = true) {
    let tafel = null;
    const zu = () => {
      if (!tafel) { return; }
      tafel.remove(); tafel = null; knopf.classList.remove('an');
      document.removeEventListener('pointerdown', daneben, true);
      document.removeEventListener('keydown', esc, true);
    };
    const daneben = (e) => { if (tafel && !tafel.contains(e.target) && e.target !== knopf) { zu(); } };
    const esc = (e) => { if (e.key === 'Escape') { zu(); } };
    const schieber = (name, key, min, max) => {
      const w = quelle.lesen()[key];
      const z = mk('<div class="dtFlZeile"><span class="dtFlName">' + name + '</span>' +
        '<input type="range" min="' + min + '" max="' + max + '" value="' + w + '">' +
        '<span class="dtFlWert">' + w + '</span></div>');
      const r = z.querySelector('input'), n = z.querySelector('.dtFlWert');
      r.addEventListener('input', () => { quelle.setzen(key, Number(r.value)); n.textContent = r.value; });
      return z;
    };
    const knoepfe = (name, key, werte) => {
      const z = mk('<div class="dtFlZeile"><span class="dtFlName">' + name + '</span><span class="dtFlKn"></span></div>');
      const reihe = z.querySelector('.dtFlKn');
      const malen = () => reihe.querySelectorAll('b').forEach((b, i) =>
        b.classList.toggle('an', quelle.lesen()[key] === werte[i][1]));
      werte.forEach(([t, v, titel]) => {
        const b = mk('<b>' + t + '</b>');
        if (titel) { b.title = titel; }
        b.addEventListener('click', () => { quelle.setzen(key, v); malen(); });
        reihe.append(b);
      });
      malen();
      return z;
    };
    const fuss = (text, tun) => {
      const z = mk('<div class="dtFlZeile dtFlFuss"><b class="dtFlZurueck"></b></div>');
      const b = z.querySelector('b');
      b.textContent = text;
      b.addEventListener('click', () => tun());
      return z;
    };
    const auf = () => {
      tafel = mk('<div class="dtFlyout"></div>');
      if (id) { tafel.id = id; }
      tafel.append(...fuellen({ schieber, knoepfe, fuss, neu: () => { zu(); auf(); } }));
      document.body.append(tafel);
      const k = knopf.getBoundingClientRect();
      tafel.style.position = 'fixed';
      tafel.style.top = Math.round(k.bottom + 4) + 'px';
      const breit = tafel.getBoundingClientRect().width;
      // rechtsbuendig am Knopf; reicht der Platz links nicht, linksbuendig
      const rechts = Math.max(4, Math.round(window.innerWidth - k.right));
      if (window.innerWidth - rechts - breit < 4) { tafel.style.left = Math.max(4, Math.round(k.left)) + 'px'; }
      else { tafel.style.right = rechts + 'px'; }
      knopf.classList.add('an');
      document.addEventListener('pointerdown', daneben, true);
      document.addEventListener('keydown', esc, true);
    };
    if (binden) { knopf.addEventListener('click', (e) => { e.stopPropagation(); tafel ? zu() : auf(); }); }
    gebaut.push({ remove: zu });
    return { auf, zu };
  }

  // ⚙ im Panadapter-Kopf wie am Mac (Runde 80): ein Menue wie
  // PanadapterApplet::buildDisplayMenu (QMenu im App-Stil, AppTheme.h
  // applyAppBaselineQss: Grund #1a1a1e, Schrift #dcdce1, Rand #2c2c31,
  // Eintrag 4px 20px, gewaehlt #2d5885/weiss, gesperrt #58585e). Dieselben
  // Eintraege in derselben Reihenfolge; was ueber TCI nicht geht, steht
  // gesperrt da statt zu fehlen. Die alten Regler (Scheme, WF Gain, Black
  // Lvl, Fill, Grid) bleiben unter „All display settings…", wie am Mac
  // der letzte Eintrag in die Einstellungen fuehrt.
  // opt.zeiger (Runde 151): Kontextmenue am Mauszeiger statt unter einem
  // Knopf; dann gibt die Funktion { aufBei(x, y) } zurueck.
  function menueTafel(knopf, eintraege, opt = {}) {
    let tafel = null;
    let zeigerR = null;
    const zu = () => {
      if (!tafel) { return; }
      document.querySelectorAll('.dtQMenue').forEach((m) => m.remove());
      tafel = null; if (!opt.zeiger) { knopf.classList.remove('an'); }
      document.removeEventListener('pointerdown', daneben, true);
      document.removeEventListener('keydown', esc, true);
    };
    const daneben = (e) => {
      if (tafel && !e.target.closest('.dtQMenue') && (opt.zeiger || e.target !== knopf)) { zu(); }
    };
    const esc = (e) => { if (e.key === 'Escape') { zu(); } };
    const liste = (punkte, ebene) => {
      const m = mk('<div class="dtFlyout dtQMenue" role="menu"></div>');
      m.dataset.ebene = String(ebene);
      let unterOffen = null;
      const unterZu = () => { if (unterOffen) { unterOffen.remove(); unterOffen = null; } };
      punkte.forEach((p) => {
        if (p === '-') { m.append(mk('<div class="dtQTrenn"></div>')); return; }
        // QMenu::addSection: Trennstrich mit Titel (LogbookWindow::showOptionsMenu).
        if (p.kopf) {
          if (m.children.length) { m.append(mk('<div class="dtQTrenn"></div>')); }
          const kz = mk('<div class="dtQKopf"></div>'); kz.textContent = p.kopf; m.append(kz); return;
        }
        const z = mk('<div class="dtQEintrag" role="menuitem"><span class="dtQHaken"></span><span class="dtQText"></span><span class="dtQPfeil"></span></div>');
        z.querySelector('.dtQText').textContent = p.t;
        if (p.tip) { z.title = p.tip; }
        if (p.an !== undefined) { z.querySelector('.dtQHaken').textContent = p.an ? '✓' : ''; }
        if (p.unter) { z.querySelector('.dtQPfeil').textContent = '▸'; }
        if (p.aus) { z.classList.add('aus'); }
        z.addEventListener('pointerenter', () => {
          if (p.unter && !p.aus) {
            if (unterOffen && unterOffen.dataset.von === p.t) { return; }
            unterZu();
            unterOffen = liste(p.unter(), ebene + 1);
            unterOffen.dataset.von = p.t;
            document.body.append(unterOffen);
            lage(unterOffen, z.getBoundingClientRect(), true);
          } else { unterZu(); }
        });
        z.addEventListener('click', (e) => {
          e.stopPropagation();
          if (p.aus || p.unter) { return; }
          zu();
          if (p.tun) { p.tun(); }
        });
        m.append(z);
      });
      return m;
    };
    // Haupt-Menue unter dem Knopf, rechtsbuendig; Untermenue neben dem
    // Eintrag, rechts wenn Platz ist, sonst links (wie Qt).
    const lage = (m, r, seitlich) => {
      m.style.position = 'fixed';
      const b = m.getBoundingClientRect();
      if (seitlich) {
        const x = (r.right + b.width + 2 <= window.innerWidth) ? r.right + 2 : r.left - b.width - 2;
        m.style.left = Math.max(4, Math.round(x)) + 'px';
        m.style.top = Math.round(Math.max(4, Math.min(r.top - 5, window.innerHeight - b.height - 4))) + 'px';
      } else if (zeigerR) {
        // QMenu::exec(globalPos): linke obere Ecke am Zeiger, im Fenster gehalten.
        m.style.left = Math.max(4, Math.round(Math.min(r.left, window.innerWidth - b.width - 4))) + 'px';
        m.style.top = Math.max(4, Math.round(Math.min(r.top, window.innerHeight - b.height - 4))) + 'px';
      } else {
        m.style.top = Math.round(r.bottom + 2) + 'px';
        m.style.left = Math.max(4, Math.round(Math.min(r.right - b.width, window.innerWidth - b.width - 4))) + 'px';
      }
    };
    const auf = () => {
      tafel = liste(eintraege(), 0);
      document.body.append(tafel);
      lage(tafel, zeigerR || knopf.getBoundingClientRect(), false);
      if (!opt.zeiger) { knopf.classList.add('an'); }
      document.addEventListener('pointerdown', daneben, true);
      document.addEventListener('keydown', esc, true);
    };
    gebaut.push({ remove: zu });
    if (opt.zeiger) {
      return { aufBei: (x, y) => { zu(); zeigerR = { left: x, right: x, top: y, bottom: y }; auf(); } };
    }
    knopf.addEventListener('click', (e) => { e.stopPropagation(); tafel ? zu() : auf(); });
    return null;
  }

  // Die alten Regler (Runde 24) — jetzt hinter „All display settings…".
  function anzeigeFlyout(knopf) {
    return klappTafel(knopf, anzeige, (h) => {
      const sch = mk('<div class="dtFlZeile"><span class="dtFlName">Scheme:</span><select></select></div>');
      const sel = sch.querySelector('select');
      anzeige.schemen.forEach((n) => { const o = document.createElement('option'); o.value = o.textContent = n; sel.append(o); });
      sel.value = anzeige.lesen().schema;
      sel.addEventListener('change', () => anzeige.setzen('schema', sel.value));
      return [sch,
        h.schieber('WF Gain:', 'gain', 0, 100),
        h.schieber('Black Lvl:', 'black', 0, 125),
        h.knoepfe('WF Rate:', 'rate', [['1/1', 1], ['1/2', 2], ['1/4', 4]]),
        h.schieber('Fill Alpha:', 'fill', 0, 100),
        h.knoepfe('Grid Lines:', 'grid', [['On', true], ['Off', false]]),
        h.fuss('Reset', () => { Object.entries(anzeige.grund).forEach(([k, v]) => anzeige.setzen(k, v)); h.neu(); })];
    }, 'dtFlyout', false);
  }

  // ── BANDWIDTH FILTER (Runde 81) ──────────────────────────────────────────
  // Wie BandwidthFilterApplet + BandwidthFilterPane am Mac. In Martins
  // Profil LOGBUCH steht es oben in der Mitte ueber dem Panadapter
  // (861 x 205). Oben die Flaeche: versenkter Grund #050507, Durchlass als
  // Streifen in kAccent (#4a7ba8, oben Alpha 54, unten 24), Kurve in
  // kAmberText mit Verlauf, Hof und im Durchlass gefuellt, Kanten
  // kAccent.lighter(140), Griffe als erhabene Pillen 9 x 22. Oben
  // LOW/HIGH CUT mit Zahl, in der Mitte der Breitenchip, links die Kapsel
  // „RX1 · USB", unten die Achse auf runden Frequenzen. Darunter LOW /
  // WIDTH / HIGH (eintippbar), MEMORY VAR 1 · VAR 2 · ↺ Centre, SPAN AUTO.
  const BW_PAD_X = 6, BW_PAD_TOP = 30, BW_PAD_BOT = 20, BW_SCHRITT = 10;
  const bwCut = (hz) => { const m = Math.abs(hz); return m < 1000 ? m + ' Hz' : (m / 1000).toFixed(2) + ' kHz'; };
  const bwBreite = (hz) => { const m = Math.abs(hz); return m < 1000 ? m + ' Hz' : (m / 1000).toFixed(1) + ' kHz'; };
  // SPAN AUTO wie refreshPane: stufig nach der Breite, nie stufenlos.
  const bwAutoSpanne = (w) => w <= 700 ? 3000 : w <= 1600 ? 6000 : w <= 4000 ? 10000
    : w <= 7000 ? 16000 : w <= 12000 ? 25000 : 40000;
  const BW_SPANNEN = [4000, 10000, 20000, 40000];
  const bwMerk = () => { try { return JSON.parse(localStorage.getItem('handfunke.bw') || '{}') || {}; } catch (e) { return {}; } };
  const bwMerken = (m) => { try { localStorage.setItem('handfunke.bw', JSON.stringify(m)); } catch (e) {} };

  function bwPanel(mitte, vor) {
    const pnl = mk('<div class="schicht dtPnl dtBwPnl">' +
      '<div class="dtKopf dtBwKopf"><span class="caps">Bandwidth Filter</span></div>' +
      '<div class="dtBwKoerper"><canvas class="dtBwBild"></canvas>' +
      '<div class="dtBwZeile">' +
      '<label class="dtBwGr"><span class="caps">Low</span><input class="dtBwFeld" data-k="lo" inputmode="numeric"></label>' +
      '<label class="dtBwGr"><span class="caps">Width</span><input class="dtBwFeld" data-k="w" inputmode="numeric"></label>' +
      '<label class="dtBwGr"><span class="caps">High</span><input class="dtBwFeld" data-k="hi" inputmode="numeric"></label>' +
      '<div class="dtBwGr dtBwMem"><span class="caps">Memory</span><span class="dtBwKn">' +
      '<button type="button" class="dtReiter dtBwVar" data-i="0">VAR 1</button>' +
      '<button type="button" class="dtReiter dtBwVar" data-i="1">VAR 2</button>' +
      '<button type="button" class="dtReiter dtBwMitte" title="Put the passband back where this mode wants it — on the sidetone for CW, at the default low cut for SSB.">↺ Centre</button></span></div>' +
      '<span class="dtBwDehn"></span>' +
      '<div class="dtBwGr dtBwSpan"><span class="caps">Span</span><button type="button" class="dtReiter dtBwSpanKn" title="How much band the panes show. Click to cycle.">AUTO</button></div>' +
      '</div></div></div>');
    mitte.insertBefore(pnl, vor);
    gebaut.push(pnl);
    const cv = pnl.querySelector('canvas'), ctx = cv.getContext('2d');
    const felder = {};
    pnl.querySelectorAll('.dtBwFeld').forEach((f) => { felder[f.dataset.k] = f; });
    let ziehen = null, schweben = null;

    const spanne = (b) => {
      const m = bwMerk();
      if (m.span > 0) { return m.span; }
      return bwAutoSpanne(b.lo === null ? 2700 : b.hi - b.lo);
    };
    const geo = () => {
      const w = cv.clientWidth, h = cv.clientHeight;
      return { w, h, l: BW_PAD_X, t: BW_PAD_TOP, rw: Math.max(1, w - 2 * BW_PAD_X), rh: Math.max(1, h - BW_PAD_TOP - BW_PAD_BOT) };
    };
    const hzZuX = (g, sp, hz) => g.l + Math.round((hz + sp / 2) / sp * g.rw);
    const xZuHz = (g, sp, x) => Math.round((x - g.l) / g.rw * sp - sp / 2);
    const zone = (g, sp, b, x) => {
      if (b.lo === null) { return null; }
      const xl = hzZuX(g, sp, b.lo), xh = hzZuX(g, sp, b.hi);
      const nl = Math.abs(x - xl) <= 6, nh = Math.abs(x - xh) <= 6;
      if (nl && nh) { return Math.abs(x - xl) <= Math.abs(x - xh) ? 'lo' : 'hi'; }
      if (nl) { return 'lo'; }
      if (nh) { return 'hi'; }
      return (x > xl && x < xh) ? 'mitte' : null;
    };
    let mittel = null;
    const glasChip = (x, y, w, h, r) => {
      ctx.save();
      ctx.beginPath(); ctx.roundRect(x + 0.5, y + 0.5, w, h, r);
      ctx.fillStyle = '#000'; ctx.fill(); ctx.strokeStyle = '#2c2c31'; ctx.lineWidth = 1; ctx.stroke();
      ctx.fillStyle = 'rgba(255,255,255,' + (18 / 255).toFixed(3) + ')'; ctx.fillRect(x + 2, y + 1, w - 3, 1);
      ctx.fillStyle = 'rgba(0,0,0,' + (90 / 255).toFixed(3) + ')'; ctx.fillRect(x + 2, y + 2, w - 3, 1);
      ctx.restore();
    };
    const MONO = 'Menlo,ui-monospace, monospace';
    const malen = () => {
      if (!pnl.isConnected || pnl.offsetParent === null) { return; }
      const dpr = window.devicePixelRatio || 1;
      const g = geo();
      if (g.w < 10 || g.h < 10) { return; }
      if (cv.width !== Math.round(g.w * dpr) || cv.height !== Math.round(g.h * dpr)) {
        cv.width = Math.round(g.w * dpr); cv.height = Math.round(g.h * dpr);
      }
      ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
      const b = bw.lesen(), sp = spanne(b);
      const W = g.w, H = g.h, bot = g.t + g.rh;
      // Grund: versenkt (paintInsetTop)
      ctx.fillStyle = '#050507'; ctx.fillRect(0, 0, W, H);
      [110, 70, 40, 18].forEach((a, i) => { ctx.fillStyle = 'rgba(0,0,0,' + (a / 255).toFixed(3) + ')'; ctx.fillRect(0, 1 + i, W, 1); });
      ctx.fillStyle = 'rgba(255,255,255,' + (18 / 255).toFixed(3) + ')'; ctx.fillRect(0, 0, W, 1);
      ctx.fillStyle = 'rgba(255,255,255,' + (6 / 255).toFixed(3) + ')'; ctx.fillRect(0, H - 1, W, 1);
      // Marken auf runden Frequenzen
      const stepHz = sp <= 6000 ? 1000 : sp <= 24000 ? 2000 : 5000;
      const marken = [];
      if (b.vfo) {
        for (let f = Math.ceil((b.vfo - sp / 2) / stepHz) * stepHz; f <= b.vfo + sp / 2; f += stepHz) { marken.push(Math.round(f - b.vfo)); }
      }
      ctx.fillStyle = 'rgba(138,143,150,' + (28 / 255).toFixed(3) + ')';
      marken.forEach((hz) => ctx.fillRect(hzZuX(g, sp, hz), g.t - 6, 1, bot - g.t + 7));
      const hat = b.lo !== null;
      const xl = hat ? hzZuX(g, sp, b.lo) : 0, xh = hat ? hzZuX(g, sp, b.hi) : 0;
      // Durchlass folgt dem Spectrum scheme des Panadapters (Bote, Vorgabe
      // kFolgtPanadapter); Standard = kAccent-Glas.
      const bwWahl = bwMerk().schema;
      const sch = anzeige && anzeige.durchlass && anzeige.durchlass[bwWahl || anzeige.lesen().pSchema];
      const rgba = (h, a) => 'rgba(' + parseInt(h.slice(1, 3), 16) + ',' + parseInt(h.slice(3, 5), 16) + ',' + parseInt(h.slice(5, 7), 16) + ',' + a.toFixed(3) + ')';
      if (hat && sch) {
        const gr = ctx.createLinearGradient(0, 0, 0, H);
        gr.addColorStop(0, rgba(sch[0], sch[1])); gr.addColorStop(1, rgba(sch[0], sch[2]));
        ctx.fillStyle = gr; ctx.fillRect(xl, 0, Math.max(1, xh - xl), H);
        ctx.fillStyle = rgba(sch[3], 190 / 255); ctx.fillRect(xl, 0, 1, H); ctx.fillRect(xh, 0, 1, H);
      } else if (hat) {
        const gr = ctx.createLinearGradient(0, 0, 0, H);
        gr.addColorStop(0, 'rgba(74,123,168,' + (54 / 255).toFixed(3) + ')');
        gr.addColorStop(1, 'rgba(74,123,168,' + (24 / 255).toFixed(3) + ')');
        ctx.fillStyle = gr; ctx.fillRect(xl, 0, Math.max(1, xh - xl), H);
        ctx.fillStyle = 'rgba(255,255,255,' + (26 / 255).toFixed(3) + ')'; ctx.fillRect(xl + 1, 0, Math.max(0, xh - xl - 2), 1);
      }
      // Nulllinie = VFO
      ctx.fillStyle = '#2c2c31'; ctx.fillRect(hzZuX(g, sp, 0), g.t - 6, 1, bot - g.t + 7);
      // Das Signal
      const top = g.t + 6, unten = bot - 2;
      const n = Math.max(2, Math.min(400, Math.round(g.rw)));
      const spur = b.vfo ? bw.ausschnitt(b.vfo - sp / 2, b.vfo + sp / 2, n) : null;
      if (spur && unten > top) {
        const sor = Float32Array.from(spur).sort();
        const lo = sor[Math.floor(sor.length / 10)], spitze = sor[sor.length - 1];
        const hi = Math.max(lo + 40, spitze + 3);
        const ys = (unten - top) / (hi - lo);
        const yv = (v) => Math.max(top, Math.min(unten, unten - (v - lo) * ys));
        const xv = (i) => g.l + (g.rw - 1) * i / (spur.length - 1);
        // Pegelraster mit dBm-Marke
        ctx.font = '9px ' + MONO;
        const abst = (unten - top) / 4;
        for (let k = 1; k <= 3; k++) {
          const y = Math.round(unten - (unten - top) * k / 4);
          ctx.fillStyle = 'rgba(138,143,150,' + (44 / 255).toFixed(3) + ')'; ctx.fillRect(g.l + 1, y, g.rw - 2, 1);
          if (!(abst >= 14) && !(abst >= 10 && k === 2)) { continue; }
          ctx.fillStyle = '#7e7e85'; ctx.textAlign = 'right'; ctx.textBaseline = 'middle';
          ctx.fillText(String(Math.round(lo + (hi - lo) * k / 4)), g.l + g.rw - 4, y);
        }
        const pfad = new Path2D();
        pfad.moveTo(g.l, unten);
        for (let i = 0; i < spur.length; i++) { pfad.lineTo(xv(i), yv(spur[i])); }
        pfad.lineTo(g.l + g.rw - 1, unten); pfad.closePath();
        const linie = new Path2D();
        for (let i = 0; i < spur.length; i++) { i ? linie.lineTo(xv(i), yv(spur[i])) : linie.moveTo(xv(i), yv(spur[i])); }
        const amb = (a) => 'rgba(216,165,95,' + (a / 255).toFixed(3) + ')';
        let v = ctx.createLinearGradient(0, top, 0, unten);
        v.addColorStop(0, amb(96)); v.addColorStop(1, amb(0));
        ctx.fillStyle = v; ctx.fill(pfad);
        if (hat) {
          ctx.save();
          const a = Math.max(g.l, Math.min(g.l + g.rw, xl)), e = Math.max(g.l, Math.min(g.l + g.rw, xh));
          ctx.beginPath(); ctx.rect(a, top, Math.max(1, e - a), unten - top + 1); ctx.clip();
          v = ctx.createLinearGradient(0, top, 0, unten);
          v.addColorStop(0, amb(150)); v.addColorStop(1, amb(64));
          ctx.fillStyle = v; ctx.fill(pfad);
          ctx.restore();
        }
        ctx.lineJoin = 'round'; ctx.lineCap = 'round';
        [[8, 14], [4, 30], [2.5, 60]].forEach(([w, a]) => { ctx.strokeStyle = amb(a); ctx.lineWidth = w; ctx.stroke(linie); });
        ctx.strokeStyle = '#d8a55f'; ctx.lineWidth = 0.75; ctx.stroke(linie);
        // Die blasse Bezugslinie: geglaetteter Mittelwert (0,02)
        if (!mittel || mittel.length !== spur.length) { mittel = Float32Array.from(spur); }
        else { for (let i = 0; i < spur.length; i++) { mittel[i] = mittel[i] * 0.98 + spur[i] * 0.02; } }
        ctx.beginPath();
        for (let i = 0; i < mittel.length; i++) { i ? ctx.lineTo(xv(i), yv(mittel[i])) : ctx.moveTo(xv(i), yv(mittel[i])); }
        ctx.strokeStyle = 'rgba(126,126,133,' + (60 / 255).toFixed(3) + ')'; ctx.lineWidth = 1; ctx.stroke();
      }
      if (hat) {
        // Kanten und Griffe
        const kante = '#6cacd4';   // kAccent.lighter(140)
        ctx.fillStyle = kante; ctx.fillRect(xl, 0, 1, H); ctx.fillRect(xh, 0, 1, H);
        const cy = Math.round(g.t + g.rh / 2);
        const griff = (x, aktiv) => {
          const gx = x - 4, gy = cy - 11;
          ctx.save();
          ctx.beginPath(); ctx.roundRect(gx + 0.5, gy + 1.5, 9, 22, 4); ctx.strokeStyle = 'rgba(0,0,0,.55)'; ctx.lineWidth = 1; ctx.stroke();
          const gg = ctx.createLinearGradient(0, gy, 0, gy + 22);
          gg.addColorStop(0, aktiv ? '#131317' : '#222227'); gg.addColorStop(1, aktiv ? '#0d0d10' : '#141417');
          ctx.beginPath(); ctx.roundRect(gx + 0.5, gy + 0.5, 9, 22, 4); ctx.fillStyle = gg; ctx.fill();
          ctx.strokeStyle = kante; ctx.lineWidth = aktiv ? 1.5 : 1; ctx.stroke();
          ctx.fillStyle = 'rgba(255,255,255,' + (26 / 255).toFixed(3) + ')'; ctx.fillRect(gx + 3, gy + 1, 4, 1);
          ctx.fillStyle = 'rgba(108,172,212,.85)'; ctx.fillRect(x, gy + 6, 1, 10);
          ctx.restore();
        };
        griff(xl, schweben === 'lo' || (ziehen && ziehen.z === 'lo'));
        griff(xh, schweben === 'hi' || (ziehen && ziehen.z === 'hi'));
        // Beschriftungen oben
        const platz = xh - xl;
        const wort = platz >= 190;
        const wt = bwBreite(b.hi - b.lo);
        ctx.font = '11px ' + MONO;
        const chipW = ctx.measureText(wt).width + 18;
        const valW = Math.max(ctx.measureText(bwCut(b.lo)).width, ctx.measureText(bwCut(b.hi)).width);
        const zahlen = platz >= chipW + 2 * (valW + 14);
        const lsb = b.lo < 0 && b.hi <= 0;
        if (wort) {
          ctx.font = '600 8px -apple-system, system-ui, sans-serif'; ctx.fillStyle = '#7e7e85'; ctx.textBaseline = 'middle';
          if (ctx.letterSpacing !== undefined) { ctx.letterSpacing = '1.44px'; }   // 8 px x 0,18 (Runde 114)
          ctx.textAlign = 'left'; ctx.fillText(lsb ? 'HIGH CUT' : 'LOW CUT', xl + 5, 6);
          ctx.textAlign = 'right'; ctx.fillText(lsb ? 'LOW CUT' : 'HIGH CUT', xh - 5, 6);
          if (ctx.letterSpacing !== undefined) { ctx.letterSpacing = '0px'; }
        }
        ctx.font = '11px ' + MONO; ctx.fillStyle = '#dcdce1'; ctx.textBaseline = 'middle';
        if (zahlen) {
          const yv2 = wort ? 18.5 : 10.5;
          ctx.textAlign = 'left'; ctx.fillText(bwCut(b.lo), xl + 5, yv2);
          ctx.textAlign = 'right'; ctx.fillText(bwCut(b.hi), xh - 5, yv2);
        }
        const cx = (xl + xh) / 2;
        glasChip(Math.round(cx - chipW / 2), 7, Math.round(chipW), 19, 7);
        ctx.fillStyle = '#dcdce1'; ctx.textAlign = 'center'; ctx.fillText(wt, cx, 17);
      }
      // Kapsel „RX1 · USB"
      {
        const t = 'RX' + (b.trx + 1) + (b.mode ? ' · ' + b.mode.toUpperCase() : '');
        ctx.font = '600 8px -apple-system, system-ui, sans-serif';
        if (ctx.letterSpacing !== undefined) { ctx.letterSpacing = '1.44px'; }   // 8 px x 0,18 (Runde 114)
        const tw = Math.round(ctx.measureText(t).width + 14);
        glasChip(4, 4, tw, 14, 7);
        ctx.fillStyle = '#a6a6ac'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle'; ctx.fillText(t, 4 + tw / 2, 11.5);
        if (ctx.letterSpacing !== undefined) { ctx.letterSpacing = '0px'; }
      }
      // Achse
      ctx.font = '9px ' + MONO; ctx.fillStyle = '#7e7e85'; ctx.textBaseline = 'middle'; ctx.textAlign = 'center';
      if (!b.vfo) { ctx.fillText('no radio', W / 2, H - BW_PAD_BOT / 2); return; }
      let jede = 1;
      if (marken.length >= 2) {
        const breit = Math.max(...marken.map((hz) => ctx.measureText(((b.vfo + hz) / 1e6).toFixed(3)).width));
        const abst = Math.abs(hzZuX(g, sp, marken[1]) - hzZuX(g, sp, marken[0]));
        if (abst > 0) { while (jede * abst < breit + 10) { jede++; } }
      }
      let rechtsZuletzt = -1000;
      marken.forEach((hz, i) => {
        if (i % jede) { return; }
        const t = ((b.vfo + hz) / 1e6).toFixed(3), tw = ctx.measureText(t).width + 8;
        let li = hzZuX(g, sp, hz) - tw / 2;
        li = Math.max(1, Math.min(li, W - 1 - tw));
        if (li < rechtsZuletzt + 4) { return; }
        rechtsZuletzt = li + tw;
        ctx.fillText(t, li + tw / 2, H - BW_PAD_BOT + 8.5);
      });
    };

    // Zahlenfelder und Knoepfe nachziehen
    const zahlenZeigen = () => {
      const b = bw.lesen();
      // Wie am Mac ohne Vorzeichen: LOW ist die nahe Kante (bei LSB die
      // obere), HIGH die ferne.
      const lsb = b.lo !== null && b.lo < 0 && b.hi <= 0;
      const werte = b.lo === null ? { lo: '', w: '', hi: '' }
        : { lo: lsb ? Math.abs(b.hi) : b.lo, w: b.hi - b.lo, hi: lsb ? Math.abs(b.lo) : b.hi };
      for (const k of ['lo', 'w', 'hi']) {
        const f = felder[k];
        if (document.activeElement === f) { continue; }
        const t = werte[k] === '' ? '——' : werte[k] + ' Hz';
        if (f.value !== t) { f.value = t; }
      }
      const m = bwMerk(), vars = (m.vars && m.vars[b.art]) || [];
      pnl.querySelectorAll('.dtBwVar').forEach((k) => {
        const i = +k.dataset.i, v = vars[i];
        const t = v ? ((v[1] - v[0]) >= 1000 ? ((v[1] - v[0]) / 1000).toFixed(1) + 'k' : String(v[1] - v[0])) : 'VAR ' + (i + 1);
        if (k.textContent !== t) { k.textContent = t; }
        k.title = v ? 'VAR ' + (i + 1) + ': ' + v[0] + ' Hz … ' + v[1] + ' Hz -- click recalls it, right-click overwrites it.'
          : 'Still empty. VAR 1 fills itself as soon as you drag the filter; right-click stores the current setting.';
        k.classList.toggle('leer', !v);
      });
      // Eng: zuerst fallen die Wortmarken, dann Memory (resizeEvent).
      const zeile = pnl.querySelector('.dtBwZeile'), bz = pnl.clientWidth;
      if (bz > 0) { zeile.classList.toggle('eng', bz < 640); zeile.classList.toggle('sehrEng', bz < 470); }
      const sk = pnl.querySelector('.dtBwSpanKn'), t = m.span > 0 ? (m.span / 1000) + ' kHz' : 'AUTO';
      if (sk.textContent !== t) { sk.textContent = t; }
    };
    const varAblegen = (i) => {
      const b = bw.lesen();
      if (b.lo === null) { return; }
      const m = bwMerk(); m.vars = m.vars || {}; m.vars[b.art] = m.vars[b.art] || [];
      m.vars[b.art][i] = [b.lo, b.hi]; bwMerken(m); zahlenZeigen();
    };
    pnl.querySelectorAll('.dtBwVar').forEach((k) => {
      k.addEventListener('click', () => {
        const b = bw.lesen(), v = ((bwMerk().vars || {})[b.art] || [])[+k.dataset.i];
        if (v) { bw.setzen(v[0], v[1]); }
      });
      k.addEventListener('contextmenu', (e) => { e.preventDefault(); varAblegen(+k.dataset.i); });
    });
    // ↺ Centre: der Durchlass dahin, wo die Betriebsart ihn will -- CW um
    // den Ton (in der App: um 0, wie die Filterpillen), Sprache ab 100 Hz,
    // AM/FM symmetrisch. Die Breite bleibt.
    pnl.querySelector('.dtBwMitte').addEventListener('click', () => {
      const b = bw.lesen();
      if (b.lo === null) { return; }
      const w = b.hi - b.lo, lsb = b.lo < 0 && b.hi <= 0;
      if (b.art === 'cw' || b.art === 'am') { bw.setzen(-Math.round(w / 2), Math.round(w / 2)); }
      else if (lsb) { bw.setzen(-100 - w, -100); }
      else { bw.setzen(100, 100 + w); }
    });
    pnl.querySelector('.dtBwSpanKn').addEventListener('click', () => {
      const m = bwMerk(), i = BW_SPANNEN.indexOf(m.span);
      m.span = !(m.span > 0) ? BW_SPANNEN[0] : (i + 1 < BW_SPANNEN.length ? BW_SPANNEN[i + 1] : 0);
      bwMerken(m); zahlenZeigen(); malen();
    });
    // LOW / WIDTH / HIGH eintippen (erst bei Enter oder Verlassen).
    // WIDTH haelt die nahe Kante (SSB) bzw. die Mitte (CW, AM).
    Object.values(felder).forEach((f) => {
      f.addEventListener('focus', () => { f.value = f.value.replace(/[^0-9]/g, ''); f.select(); });
      const uebernehmen = () => {
        const z = parseInt(f.value.replace(/[^0-9]/g, ''), 10), b = bw.lesen();
        if (!Number.isFinite(z) || b.lo === null) { zahlenZeigen(); return; }
        const lsb = b.lo < 0 && b.hi <= 0;
        let lo = b.lo, hi = b.hi;
        if (f.dataset.k === 'lo') { if (lsb) { hi = -z; } else { lo = z; } }
        else if (f.dataset.k === 'hi') { if (lsb) { lo = -z; } else { hi = z; } }
        else if (b.art === 'cw' || b.art === 'am') { const c = (lo + hi) / 2; lo = Math.round(c - z / 2); hi = Math.round(c + z / 2); }
        else if (lsb) { lo = hi - z; } else { hi = lo + z; }
        if (hi - lo >= BW_SCHRITT) { bw.setzen(lo, hi); }
        f.blur();
      };
      f.addEventListener('keydown', (e) => { if (e.key === 'Enter') { e.preventDefault(); uebernehmen(); } if (e.key === 'Escape') { f.blur(); } });
      f.addEventListener('blur', () => setTimeout(zahlenZeigen, 0));
      f.addEventListener('change', uebernehmen);
    });
    // Ziehen: Kanten und Durchlass, in 10-Hz-Schritten (kStepHz). VAR 1
    // fuellt sich dabei von selbst (SliceModel::setFilterByHand).
    cv.addEventListener('pointerdown', (e) => {
      const g = geo(), b = bw.lesen(), sp = spanne(b), r = cv.getBoundingClientRect();
      const z = zone(g, sp, b, e.clientX - r.left);
      if (!z) { return; }
      ziehen = { z, x0: e.clientX - r.left, lo: b.lo, hi: b.hi, sp };
      cv.setPointerCapture(e.pointerId);
      e.preventDefault();
    });
    cv.addEventListener('pointermove', (e) => {
      const g = geo(), r = cv.getBoundingClientRect(), x = e.clientX - r.left;
      if (!ziehen) {
        const b = bw.lesen(), z = zone(g, spanne(b), b, x);
        if (z !== schweben) { schweben = z; cv.style.cursor = z === 'lo' || z === 'hi' ? 'ew-resize' : z === 'mitte' ? 'grab' : ''; }
        return;
      }
      const d = Math.round((xZuHz(g, ziehen.sp, x) - xZuHz(g, ziehen.sp, ziehen.x0)) / BW_SCHRITT) * BW_SCHRITT;
      let lo = ziehen.lo, hi = ziehen.hi;
      if (ziehen.z === 'mitte') { lo += d; hi += d; }
      if (ziehen.z === 'lo') { lo += d; }
      if (ziehen.z === 'hi') { hi += d; }
      if (hi - lo < BW_SCHRITT) { if (ziehen.z === 'lo') { lo = hi - BW_SCHRITT; } else { hi = lo + BW_SCHRITT; } }
      if (lo !== ziehen.zl || hi !== ziehen.zh) { ziehen.zl = lo; ziehen.zh = hi; bw.setzen(lo, hi); }
    });
    const loslassen = () => {
      if (!ziehen) { return; }
      const geaendert = ziehen.zl !== undefined;
      ziehen = null;
      if (geaendert) { setTimeout(() => varAblegen(0), 300); }
    };
    cv.addEventListener('pointerup', loslassen);
    cv.addEventListener('pointercancel', loslassen);
    cv.addEventListener('pointerleave', () => { if (!ziehen && schweben) { schweben = null; cv.style.cursor = ''; } });
    const takt = setInterval(() => { malen(); zahlenZeigen(); }, 100);
    gebaut.push({ remove: () => clearInterval(takt) });
    malen(); zahlenZeigen();
  }

  // Eintraege wie buildDisplayMenu. `lupe` = { an(), setzen(bool) }.
  const MAC_NUR = 'Am Mac in Longpath; über TCI hier nicht verfügbar';
  function anzeigeMenue(knopf, lupe) {
    const alle = anzeigeFlyout(knopf);
    const nicht = (t) => ({ t, an: false, aus: true, tip: MAC_NUR });
    // Waterfall scheme: Longpaths sechs Schemata -> die gleichnamigen
    // Paletten der App (SCHEMEN in app.js, aus SpectrumWidget.cpp).
    const WF_SCHEMEN = [['Standard', 'Default'], ['FT8 amber', 'FT8 amber'], ['Brass (muted)', 'Muted'],
      ['Teal green', 'Teal green'], ['Slate blue', 'Slate blue'], ['Night', 'Night']];
    // Waterfall speed: die App schreibt je eingetroffenem Spektrum eine
    // Zeile; langsamer heisst jede 2./4. — die ms sind gemessen, nicht
    // behauptet (anzeige.msJeZeile).
    const TEMPI = [['Normal', 1], ['Slow', 2], ['Very slow', 4]];
    menueTafel(knopf, () => {
      const o = anzeige.lesen();
      const ms = anzeige.msJeZeile ? anzeige.msJeZeile() : 0;
      return [
        { t: 'Frequency readout', an: o.zFreq, tun: () => anzeige.setzen('zFreq', !o.zFreq) },
        { t: 'SWR readout', an: o.zSwr, tun: () => anzeige.setzen('zSwr', !o.zSwr) },
        { t: 'S-meter readout', an: o.zS, tun: () => anzeige.setzen('zS', !o.zS) },
        '-',
        nicht('Bandwidth label'), nicht('Signal brackets (width, SNR)'), nicht('Gap finder (CQ)'),
        { t: 'S-units on the scale', an: o.sSkala, tun: () => anzeige.setzen('sSkala', !o.sSkala),
          tip: 'S1…S9, +10…+60 instead of dBm.' },
        { t: 'Passband magnifier', an: lupe.an(), tun: () => lupe.setzen(!lupe.an()),
          tip: 'Shows ±10 kHz around the VFO with the passband' },
        '-',
        { t: 'Trace smoothing', tip: 'Draws the spectrum line smoothed; narrow signals get lower. Medium, Strong and Very strong also react 2, 4 and 8 times faster than Off and Light.',
          unter: () => ['Off', 'Light', 'Medium', 'Strong', 'Very strong'].map((n, i) =>
            ({ t: n, an: o.glatt === i, tun: () => anzeige.setzen('glatt', i) })) },
        { t: 'Trace speed', tip: 'How quickly the spectrum line follows the signal. The waterfall is not changed.',
          unter: () => {
            const l = [['Very fast', 50], ['Fast', 150], ['Medium', 350], ['Slow', 1000], ['Very slow', 2500]];
            const z = l.map(([n, ms]) => ({ t: n + ' (' + ms + ' ms)', an: o.spurMs === ms, tun: () => anzeige.setzen('spurMs', ms) }));
            if (!l.some(([, ms]) => ms === o.spurMs)) { z.push({ t: 'Custom (' + o.spurMs + ' ms)', an: true, aus: true }); }
            return z;
          } },
        nicht('Hold receive picture while transmitting'), nicht('TX passband in RX colour'),
        { t: 'Spectrum scheme', unter: () => ['Standard', 'FT8 amber', 'Brass (muted)', 'Teal green', 'Slate blue', 'Night'].map((n) =>
          ({ t: n, an: (o.pSchema || 'Standard') === n, tun: () => anzeige.setzen('pSchema', n) })) },
        { t: 'Waterfall scheme', unter: () => WF_SCHEMEN.map(([n, s]) =>
          ({ t: n, an: o.schema === s, tun: () => anzeige.setzen('schema', s) })) },
        { t: 'Waterfall speed', unter: () => TEMPI.map(([n, r]) =>
          ({ t: ms > 0 ? n + ' (' + Math.round(ms * r / (o.rate || 1)) + ' ms)' : n,
             an: o.rate === r, tun: () => anzeige.setzen('rate', r) })) },
        '-',
        { t: 'Spots', unter: () => {
          // kSpotQuellen: Reihenfolge und Namen des Spot Hub
          const Q = [['Cluster', 'DX Cluster'], ['RBN', 'RBN'], ['WSJT-X', 'WSJT-X'], ['SpotCollector', 'SpotCollector'],
            ['POTA', 'POTA'], ['FreeDV', 'FreeDV'], ['PSK', 'PSK Reporter'], ['Roundtable', 'Roundtable'],
            ['Longpath', 'Own decoder (FT8, RTTY)']];
          const aus = o.spotsAus || [];
          const z = Q.map(([q, n]) => {
            const k = q.toUpperCase(), an = !aus.includes(k);
            return { t: n, an, tun: () => anzeige.setzen('spotsAus', an ? [...aus, k] : aus.filter((x) => x !== k)) };
          });
          return [...z, '-', { t: 'Show all', tun: () => anzeige.setzen('spotsAus', []) },
            { t: 'Hide all', tun: () => anzeige.setzen('spotsAus', Q.map(([q]) => q.toUpperCase())) }];
        } },
        '-',
        { t: 'Choose background image…', aus: true, tip: MAC_NUR },
        '-',
        { t: 'All display settings…', tun: () => setTimeout(() => alle.auf(), 0) },
      ];
    });
  }

  // ⚙ an S-Meter und SWR (Runde 87) als Menue wie
  // InstrumentApplet::buildContextMenu: Source, Second reading, Shape,
  // Peak hold (Show, Hold kurz/mittel/lang, Reset), Show frequency.
  // Source zeigt die Liste readingsWithScale(); waehlbar ist nur, was TCI
  // liefert (rx_sensors = RX: Signal Avg, tx_sensors = TX: SWR) -- der
  // Rest steht grau, statt erfunden zu werden.
  const QUELLEN = ['RX: Signal Peak', 'RX: Signal Avg', 'RX: Signal Max Bin', 'RX: noise floor',
    'RX: RADE-SNR', 'TX: Forward Power', 'TX: SWR'];
  function instrumentMenue(knopf, opt, quelle) {
    const NUR_MAC = 'Wie am Mac — TCI liefert nur ' + quelle;
    menueTafel(knopf, () => {
      const o = opt.lesen();
      return [
        { t: 'Source', unter: () => QUELLEN.map((q) => q === quelle
          ? { t: q, an: true, tip: 'Der Pegel, den TCI meldet' }
          : { t: q, an: false, aus: true, tip: NUR_MAC }) },
        { t: 'Second reading', unter: () => [{ t: 'none', an: true }, '-',
          ...QUELLEN.map((q) => ({ t: q, an: false, aus: true, tip: NUR_MAC }))] },
        { t: 'Shape', unter: () => [{ t: 'Zeiger', an: true },
          { t: 'Balken', an: false, aus: true, tip: 'Wie am Mac — in der App nur der Zeiger' }] },
        { t: 'Peak hold', unter: () => [
          { t: 'Show', an: !!o.zeigen, tun: () => opt.setzen('zeigen', !o.zeigen) },
          { t: 'Hold', unter: () => [['kurz', 1000], ['mittel', 3000], ['lang', 8000]].map(([n, ms]) =>
            ({ t: n + ' (' + ms / 1000 + ' s)', an: o.halten === ms, tun: () => opt.setzen('halten', ms) })) },
          '-',
          { t: 'Reset', tun: () => opt.zuruecksetzen() }] },
        '-',
        { t: 'Show frequency', an: false, aus: true, tip: 'Wie am Mac — in der App ohne Funktion' }];
    });
  }

  const hin = (el, ziel, vor = null) => {
    if (!el) { return; }
    if (!platz.has(el)) {
      const ph = document.createComment('dt');
      el.parentNode.insertBefore(ph, el);
      platz.set(el, ph);
    }
    ziel.insertBefore(el, vor);
  };
  const feldVon = (id) => { const e = $(id); return e ? e.closest('.feld') : null; };
  const gruppe = (titel, ...kinder) => {
    const g = mk('<div class="dtGruppe"></div>');
    // Ueber hin(), damit die Pillen beim Zurueck auf „Ein Schirm" wieder an
    // ihren Platz kommen (vorher blieben Band/Betriebsart/Filter/NR weg).
    kinder.forEach((k) => hin(k, g));
    g.setAttribute('aria-label', titel);
    return g;
  };

  function welcher() {
    if (mqQ.matches) { return 'handyQuer'; }
    if (!mqT.matches) { return 'handy'; }
    if (mqN.matches) { return 'notebook'; }
    return mqH.matches ? 'tabHoch' : 'tabQuer';
  }

  // Tablet hochkant: Reihenfolge wie am Telefon, die Felder darunter in zwei
  // Spalten (links Betriebsart/Band und Filter/Aufbereitung/AGC, rechts
  // Schritt/RIT/XIT, AF/PWR und die Mikrofonpruefung).
  function bauenHoch() {
    const r = mk('<div id="tabRaster"><div class="spalte"></div><div class="spalte"></div></div>');
    const ft8 = $('ft8Feld');
    ft8.parentNode.insertBefore(r, ft8.nextSibling);
    gebaut.push(r);
    const [l, re] = r.children;
    hin(feldVon('modes'), l);
    hin(feldVon('filters'), l);
    hin($('feinFeld'), re);
    hin(document.querySelector('.sliders'), re);
    hin(document.querySelector('.mikrow'), re);
  }

  // Das Raster (Tablet quer und Notebook): Spalten links/Mitte/rechts.
  function bauenRaster(nb) {
    const gitter = mk('<div id="dtGitter"></div>');
    const links = mk('<div id="dtLinks"></div>');
    const mitte = mk('<div id="dtMitte"></div>');
    const rechts = mk('<div id="dtRechts"></div>');
    gebaut.push(gitter);
    // Vorher greifen: sobald der Kopf in die (noch nicht eingehaengte) rechte
    // Spalte wandert, findet getElementById den Knopf nicht mehr.
    const logKnopf = $('logAuf');
    const kompass = $('kompassBox');
    const memFeld = $('memFeld');
    const swrTitel = document.querySelector('#swrBox .kopf .caps');

    // Links (Notebook) bzw. unter dem Bild (Tablet): Instrumente, Log, FT8.
    const log = mk('<div class="schicht dtPnl dtLogPnl"><div class="dtLogKopf"><span class="caps">Log</span></div><div id="dtLogZeilen"></div></div>');
    logZeilen = log.querySelector('#dtLogZeilen');
    // Runde 64: Zeile waehlbar wie m_recent (SelectRows, keine Aktion).
    logZeilen.addEventListener('click', (e) => {
      const tr = e.target.closest('tr[data-k]');
      if (!tr || !document.body.classList.contains('nb')) { return; }
      logWahl = tr.dataset.k;
      logZeilen.querySelectorAll('tr.gewaehlt').forEach((x) => x.classList.remove('gewaehlt'));
      tr.classList.add('gewaehlt');
    });
    hin($('instrumente'), links);
    links.append(log);
    hin($('ft8Feld'), links);
    hin(document.querySelector('.scope'), mitte);

    // Rechts: Kopf, Combined (Frequenz, Filterbreite, Schritt, AGC, RIT/XIT),
    // Regler, Mikrofon. Der Rotor ist ein Blatt (Tipp auf den Kompass).
    const comb = mk('<div id="dtCombined" class="schicht dtPnl"><div class="caps">Combined</div>' +
      '<div id="dtComb"></div>' +
      '<div class="dtZeile dtFb"><span class="caps">Filterbreite</span><span id="dtFb" class="dtW">—</span></div>' +
      '<div class="dtZeile dtFb"><span class="caps">Schritt</span><span id="dtSchr" class="dtW">100 Hz</span></div>' +
      '<div class="dtZeile dtAgc"><span class="caps">AGC</span><span id="dtAgcW"></span></div>' +
      '<div id="dtVersatz"></div></div>');
    fbText = comb.querySelector('#dtFb');
    const kopfzeile = document.querySelector('header');
    if (!nb) { hin(kopfzeile, rechts); }
    rechts.append(comb);
    if (nb) {
      // Wie Longpath (2026-11-30): die Frequenz steht im Panadapter-Kopf,
      // nicht im Combined-Panel. Kopfleiste „PANADAPTER · Mitte" darueber.
      const kopf = mk('<div id="dtPanKopf" class="dtKopf"><span class="dtPunkt"></span>' +
        '<span class="caps">Panadapter · <span id="dtPanHz">—</span></span></div>');
      mitte.insertBefore(kopf, mitte.firstChild);
      gebaut.push(kopf);
      // „Ton" rechts im Kopf wie am Mac (2026-12-03): leuchtet, solange der
      // Ton laeuft. Er tippt TON EIN an -- kein zweiter Weg. Ausschalten kann
      // die App den Ton nicht, darum tut der leuchtende Knopf nichts.
      // „2D"/„3D" vor „Ton" wie am Mac (PanadapterApplet m_btn3d,
      // 2026-12-03): nennt den ZUSTAND, nicht das Ziel. Tippt den
      // Raumbild-Knopf im Bild an -- kein zweiter Weg; der ist am
      // Notebook ausgeblendet, unten links sitzt die Zoomleiste.
      const raum = mk('<button type="button" class="dtReiter dtRaum" title="Flat trace or 3D surface — switches the waterfall between 2D and 3D">2D</button>');
      kopf.append(raum);
      raum.addEventListener('click', () => { const k = $('raumknopf'); if (k) { k.click(); } });
      const raumZeigen = () => {
        const an = !!$('raumknopf') && $('raumknopf').classList.contains('an');
        raum.textContent = an ? '3D' : '2D';
      };
      raumZeigen();
      gebaut.push(raum);
      // „MAG" zwischen 2D und Ton wie am Mac (PanadapterApplet m_btnLupe,
      // 2026-12-03): Lupe ±10 kHz um den VFO ein/aus, der Knopf zeigt den
      // Zustand. Getragen von der Klasse body.lupe, gemalt in app.js
      // (lupeZeichnen); gemerkt im Browser.
      const lupe = mk('<button type="button" class="dtReiter dtLupe" title="Show or hide the magnifier (±10 kHz around the VFO)">MAG</button>');
      kopf.append(lupe);
      const lupeSetzen = (an) => {
        document.body.classList.toggle('lupe', an);
        lupe.classList.toggle('an', an);
        try { localStorage.setItem('handfunke.lupe', an ? '1' : '0'); } catch (e) {}
      };
      lupeSetzen((() => { try { return localStorage.getItem('handfunke.lupe') === '1'; } catch (e) { return false; } })());
      lupe.addEventListener('click', () => lupeSetzen(!document.body.classList.contains('lupe')));
      gebaut.push(lupe, { remove: () => document.body.classList.remove('lupe') });
      const ton = mk('<button type="button" class="dtReiter dtTon">Ton</button>');
      kopf.append(ton);
      ton.addEventListener('click', () => {
        const k = $('tonAn');
        if (k && !k.hidden) { k.click(); }
      });
      const tonTakt = setInterval(() => {
        raumZeigen();
        const k = $('tonAn');
        const laeuft = !!k && k.hidden;
        ton.classList.toggle('an', laeuft);
        // Aus: „TON EIN" mit Rand in Bernstein, sonst haelt man ihn fuer
        // eine Beschriftung (Betreiber 03.12.: „gerade kein ton").
        // Runde 27 (2026-12-04, „ganz genau"): wie am Mac immer „Ton" --
        // an Bernstein gefuellt, aus eine graue Pille. Den Hinweis, dass der
        // Ton aus ist, gibt die Zustandszeile unten („Ton aus — auf „Ton" tippen").
        ton.textContent = laeuft ? 'Ton' : k && k.textContent === 'TON?' ? 'TON?' : 'Ton';
        ton.classList.toggle('aus', !laeuft);
        ton.title = laeuft ? 'Ton läuft' : 'Ton einschalten';
      }, 250);
      gebaut.push({ remove: () => clearInterval(tonTakt) });
      // Zwei Kopfzeilen wie am Mac (Runde 20, 2026-12-03): oben die
      // Fensterleiste „PANADAPTER PAN-0" (WindowTitleBar), darunter die
      // Appletzeile mit CH 0 und TX (SpectrumStatusOverlay), Trennstrich,
      // 2D · MAG · Ton, dann ⚙ und ↙ (PanadapterApplet m_btnOptions,
      // m_btnFloat). CH/TX sagen Zustand; ⚙ und ↙ sind nur Bild.
      const fenster = mk('<div id="dtPanFenster" class="dtKopf"><span class="caps">Panadapter Pan-0</span></div>');
      mitte.insertBefore(fenster, kopf);
      gebaut.push(fenster);
      // Runde 81: BANDWIDTH FILTER oben in der Mitte, wie in Martins
      // Profil LOGBUCH (ueber dem Panadapter).
      if (bw) { bwPanel(mitte, fenster); }
      const marken = mk('<span class="dtPanMarken"><span class="dtCh">CH 0</span><span class="dtTxPill">TX</span></span>');
      kopf.insertBefore(marken, raum);
      kopf.insertBefore(mk('<span class="dtPanTrenn"></span>'), raum);
      const opt = mk('<span class="dtPanKnopf dtPanOpt" title="Anzeige-Optionen">⚙</span>');
      kopf.append(opt,
        mk('<span class="dtPanKnopf" title="Ablösen — am Mac; in der App ohne Funktion">↙</span>'));
      if (anzeige) {
        anzeigeMenue(opt, { an: () => document.body.classList.contains('lupe'), setzen: lupeSetzen });
      }
      hin(document.querySelector('.vfo'), mitte, kopf.nextSibling);
      const titel = comb.querySelector('.caps');
      titel.classList.add('dtKopf');
      titel.innerHTML = '<span>Combined</span><span class="dtReiter an">RX</span>';
    } else {
      hin(document.querySelector('.vfo'), comb.querySelector('#dtComb'));
    }
    hin($('agc'), comb.querySelector('#dtAgcW'));
    hin($('agcWert'), comb.querySelector('#dtAgcW'));
    hin($('ritZeile'), comb.querySelector('#dtVersatz'));
    hin($('xitZeile'), comb.querySelector('#dtVersatz'));

    if (nb) {
      // Notebook: Pillenleiste oben ueber die ganze Breite.
      const bar = mk('<div id="dtBar"></div>');
      // ANT wie CommandBar::buildAntennaGroup (2026-12-07): app.js fuellt
      // #antBar aus `antenna_list:`; ohne Liste bleibt die Gruppe weg.
      const antBar = mk('<div class="chips" id="antBar"></div>');
      bar.append(gruppe('Band', $('bands')), gruppe('Betriebsart', $('modes')),
                 gruppe('Ant', antBar),
                 gruppe('Filter', $('filters')), gruppe('Schritt', $('schritte')),
                 gruppe('NR', $('dsp')));
      // Der orange „+" am Ende wie am Mac (WidgetPicker AddWidgetButton,
      // 19x19, Radius 6, kPlus*). Dort fuegt er Widgets hinzu; die App hat
      // keine -- er steht da, damit die Leiste aussieht wie am Mac.
      const plus = mk('<span class="dtPlus" title="Geschlossene Panels zurückholen"></span>');
      bar.append(plus);
      plusMenue(plus);
      // Zwei Zeilen je Gruppe, zeilenweise gefuellt wie die Pillenleiste in
      // Longpath (2026-11-30): oben 160 80 60 …, darunter 40 20 …. Die App
      // baut die Pillen laufend neu; der Beobachter setzt die Spaltenzahl
      // jedes Mal nach.
      const zweiZeilen = () => {
        bar.querySelectorAll('.chips').forEach((c) => {
          const n = [...c.children].filter((k) => getComputedStyle(k).display !== 'none').length;
          const sp = String(Math.max(1, Math.ceil(n / 2)));
          if (c.dataset.spalten !== sp) {
            c.dataset.spalten = sp;
            // Wie Longpath (2026-12-02): die Leiste fuellt die ganze Breite,
            // jede Pille gleich breit. Die Gruppe waechst mit ihrer
            // Spaltenzahl, die Spalten teilen sich die Gruppe.
            // Runde 112 (Martin 07.12.: „nach Quelltext"): jede Pille fest
            // 68 px wie CommandBar::kPillBreite, die Gruppen links gepackt
            // (verteileZeile(m_row, false)); nur vor dem Plus dehnt es sich.
            c.style.gridTemplateColumns = 'repeat(' + sp + ', 68px)';
            if (c.parentElement) { c.parentElement.style.flex = '0 0 auto'; }
          }
        });
      };
      const beob = new MutationObserver(zweiZeilen);
      beob.observe(bar, { childList: true, subtree: true });
      zweiZeilen();
      gebaut.push({ remove: () => beob.disconnect() });
      // Kopfzeile ueber die ganze Breite wie in Longpath (2026-11-30): Name,
      // Geraet, UTC-Uhr; LOG und TON bleiben rechts.
      hin(kopfzeile, gitter);
      const zusatz = mk('<span class="dtKopfMitte"><span class="dtMarke">Longpath</span>' +
        '<span class="dtGeraet" id="dtGeraet"></span><span class="dtTemp" id="dtTemp" hidden><b></b></span>' +
        '<span class="dtUhr" id="dtUhr"></span></span>');
      kopfzeile.insertBefore(zusatz, kopfzeile.querySelector('.spacer'));
      gebaut.push(zusatz);
      // UTC rechts vor der Lautstaerke wie TitleBar am Mac (Runde 31).
      const uhrEl = zusatz.querySelector('#dtUhr');
      kopfzeile.insertBefore(uhrEl, kopfzeile.querySelector('.spacer').nextSibling);
      gebaut.push(uhrEl);
      // Verbindungsanzeige links wie ConnectionSegment am Mac: Zustandspunkt,
      // ▲ was hinausgeht, Laufzeit, ▼ was hereinkommt (Mbps, eine Stelle).
      // Die Laufzeit kann die App nicht messen -- TCI kennt kein Ping, und
      // die Bruecke beantwortet keine Abfragen. Dann zeigt auch der Mac
      // „— ms".
      const netz = mk('<span class="dtNetz"><i id="dtNetzPunkt"></i>' +
        '<span id="dtNetzAuf">▲ 0.00 Mbps</span><span class="dtNetzMs">— ms</span>' +
        '<span id="dtNetzAb">▼ 0.00 Mbps</span></span>');
      kopfzeile.insertBefore(netz, kopfzeile.firstChild);
      gebaut.push(netz);
      // Hauptausgang rechts wie am Mac (MasterOutputWidget, 2026-12-03):
      // Lautsprecher 20x20, Schieber 100x16, Glaschip mit der Zahl. Hier ist
      // es die Lautstaerke am Geraet (AF) -- derselbe Wert wie im Combined.
      if (af) {
        const master = mk('<span class="dtMaster" title="Lautstärke an diesem Gerät">' +
          '<svg viewBox="0 0 64 64" width="20" height="20" aria-hidden="true"><path d="M10 24H22L36 12V52L22 40H10Z" fill="#a6a6ac"/>' +
          '<path d="M41.9 23.9A10 12 0 0 1 41.9 40.1M47.6 15.3A18 22 0 0 1 47.6 48.7" fill="none" stroke="#a6a6ac" stroke-width="4" stroke-linecap="round"/></svg>' +
          '<span class="dtMTrack"><i></i><b></b></span><span class="dtMWert">—</span></span>');
        kopfzeile.insertBefore(master, uhrEl.nextSibling);
        gebaut.push(master);
        const spur = master.querySelector('.dtMTrack');
        const zeig = () => {
          const v = af.lesen();
          spur.querySelector('i').style.width = v + '%';
          spur.querySelector('b').style.left = v + '%';
          master.querySelector('.dtMWert').textContent = String(v);
        };
        const nach = (ev) => {
          const r = spur.getBoundingClientRect();
          af.setzen((ev.clientX - r.left) / r.width * 100);
          zeig();
        };
        // Ziehen ueber eine eigene Marke statt hasPointerCapture: das
        // Einfangen kann scheitern (dann warf es und der Druck verpuffte).
        let zieht = false;
        spur.addEventListener('pointerdown', (e) => {
          zieht = true;
          try { spur.setPointerCapture(e.pointerId); } catch (x) { /* weiter ohne */ }
          nach(e);
        });
        spur.addEventListener('pointermove', (e) => { if (zieht) { nach(e); } });
        ['pointerup', 'pointercancel', 'lostpointercapture'].forEach((t) =>
          spur.addEventListener(t, () => { zieht = false; }));
        zeig();
        const mTakt = setInterval(zeig, 250);
        gebaut.push({ remove: () => clearInterval(mTakt) });
      }
      // Fusszeile 1:1 wie in Longpath (2026-12-03, Vorlage 30.11.).
      // Links: ☰, TNF, die vier Sendeschalter (TxSwitch: Punkt + 16 px
      // gesperrter Text, an = Messing bei MOX/TUNE, kAccent bei VOX/PS),
      // CWX DVK FDX in #3a4a5a. Mitte: der Geraetekasten (StationBlock).
      // Rechts: CAT | TCI | PA, dann ✓ PA, OVERLOAD, MIC, ON AIR
      // (StatusBadge/AdcOverloadBadge; unbenutzte gedimmt auf 0,14).
      // Die App kann das Geraet nicht ein- und ausschalten, darum steht im
      // Kasten nur der Zustand; VOX, PS und TNF meldet TCI nicht -- sie
      // stehen aus da, wie am Mac, wenn sie aus sind. Die Zustandszeile der
      // App (gekoppelt, Bild, Ton) bleibt zwischen Kasten und CAT stehen:
      // sie sagt, WARUM etwas fehlt, und das hat der Mac nicht noetig.
      const fuss = document.querySelector('footer');
      const sw = (id, text, rf) => `<span class="dtSw${rf ? ' dtRf' : ''}" id="${id}"><i>●</i>${text}</span>`;
      const fl = mk('<span class="dtZustaende"><b class="dtMenue">☰</b><b class="dtTnf">TNF</b>' +
        sw('dtMox', 'MOX', true) + sw('dtVox', 'VOX', false) + sw('dtTune', 'TUNE', true) + sw('dtPs', 'PS', false) +
        '<b class="dtNyi">CWX</b><b class="dtNyi">DVK</b><b class="dtNyi">FDX</b><i class="dtTrenn"></i></span>');
      const menue = fl.querySelector('.dtMenue');
      menue.title = 'Toggle container panel';
      menue.addEventListener('click', () => rechtsUmschalten(menue));
      gebaut.push({ remove: () => { if (rechtsVersteckt) { rechtsVersteckt = false; spaltenAnpassen(); } } });
      const station = mk('<span class="dtStation" id="dtStation"><i class="dtNetzKnopf">' +
        '<svg viewBox="0 0 28 28" width="28" height="28" aria-hidden="true"><circle class="halo" cx="14" cy="14" r="12"/>' +
        '<circle class="ring" cx="14" cy="14" r="11"/><path class="zeichen" d="M10.75 8.87A6.5 6.5 0 1 0 17.25 8.87M14 7V14.5"/></svg></i>' +
        '<span class="dtStText"><b id="dtStName"></b><small id="dtStZust"></small></span></span>');
      // SystemTile wie am Mac (Runde 92): zwei Zeilen, oben PA („PA 13.8V
      // 31.0°C", nur wenn die Station sie meldet), unten immer CPU. Die
      // Auslastung des Mac kommt ueber TCI nicht an -- es steht der Strich,
      // den der Mac vor der ersten Messung zeigt.
      const fr = mk('<span class="dtTci"><span class="dtCat"><span class="dtKachel">CAT<b>Off</b></span><i class="dtTrenn"></i></span>' +
        '<span class="dtKachel">TCI<b id="dtTciW">—</b></span>' +
        '<i class="dtTrenn"></i><span class="dtSys"><span class="dtPaZeile" id="dtPa" hidden>PA <b id="dtPaW"></b></span>' +
        '<span class="dtPaZeile dtCpu">CPU <b>—</b></span></span>' +
        '<i class="dtTrenn"></i>' +
        '<span class="dtBadge dtOk"><svg viewBox="0 0 14 14" width="14" height="14" aria-hidden="true">' +
        '<path d="M3 7.4l2.6 2.6L11 4.3" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/></svg>PA</span>' +
        '<span class="dtOvl dtDim"><small></small>OVERLOAD</span>' +
        '<span class="dtBadge dtAus dtDim"><i class="dtPunkt"></i>MIC</span></span>');
      fuss.insertBefore(fl, fuss.firstChild);
      fuss.insertBefore(station, $('fussStatus'));
      fuss.insertBefore(fr, $('onAir'));
      gebaut.push(fl, fr, station);
      gitter.append(bar);
      document.dispatchEvent(new Event('antbar'));
      hin(logKnopf, log.querySelector('.dtLogKopf'));
      // Spot-Liste unter FT8: dieselben spot_zeile:-Meldungen, aus denen das
      // Bild seine Marken malt. Antippen stimmt ab wie ein Tipp auf die Marke.
      const sp = mk('<div class="schicht dtPnl dtSpots"><div class="dtLogKopf"><span class="caps">Spots</span><span class="capsWert" id="dtSpotZahl"></span></div><div class="dtSpotListe" role="list"></div></div>');
      spotKoerper = sp.querySelector('.dtSpotListe');
      // Runde 62: am Notebook wie die Spot List (SpotHubDialog, QTableView
      // SingleSelection): ein Klick waehlt die Zeile, erst der Doppelklick
      // stimmt ab (doubleClicked -> tuneRequested). Telefon/Tablet: ein Tipp
      // stimmt ab wie bisher.
      spotKoerper.addEventListener('click', (e) => {
        const z = e.target.closest('.spZ');
        if (!z || !z.dataset.hz) { return; }
        if (document.body.classList.contains('nb')) {
          spotWahl = z.dataset.ruf + '@' + z.dataset.hz;
          spotKoerper.querySelectorAll('.spZ.gewaehlt').forEach((x) => x.classList.remove('gewaehlt'));
          z.classList.add('gewaehlt');
          return;
        }
        spotWaehlen(Number(z.dataset.hz));
      });
      // Runde 63: Hover in beide Richtungen (siehe app.js spotHoverMelden).
      const wahlZeigen = () => spotKoerper.querySelectorAll('.spZ').forEach((x) =>
        x.classList.toggle('gewaehlt', spotWahl !== '' && x.dataset.ruf + '@' + x.dataset.hz === spotWahl));
      let zeileUnterMaus = '';
      spotKoerper.addEventListener('mouseover', (e) => {
        const z = e.target.closest('.spZ');
        const k = z && z.dataset.ruf ? z.dataset.ruf + '@' + z.dataset.hz : '';
        if (k === zeileUnterMaus) { return; }
        zeileUnterMaus = k;
        document.dispatchEvent(new CustomEvent('lp-spotliste-hover',
          { detail: k ? { ruf: z.dataset.ruf, hz: Number(z.dataset.hz) } : null }));
      });
      spotKoerper.addEventListener('mouseleave', () => {
        if (!zeileUnterMaus) { return; }
        zeileUnterMaus = '';
        document.dispatchEvent(new CustomEvent('lp-spotliste-hover', { detail: null }));
      });
      const ausBild = (e) => {
        if (!document.body.classList.contains('nb') || !spotKoerper) { return; }
        const d = e.detail;
        // Wie setHoveredPanadapterSpot: die Zeile waehlen; ohne Spot
        // clearSelection().
        spotWahl = d ? d.ruf + '@' + d.hz : '';
        wahlZeigen();
      };
      document.addEventListener('lp-spot-hover', ausBild);
      gebaut.push({ remove: () => document.removeEventListener('lp-spot-hover', ausBild) });
      spotKoerper.addEventListener('dblclick', (e) => {
        const z = e.target.closest('.spZ');
        if (!z || !z.dataset.hz || !document.body.classList.contains('nb')) { return; }
        spotWaehlen(Number(z.dataset.hz));
      });
      // Rechtsklick wie die Spot List am Mac (Runde 43).
      spotKoerper.addEventListener('contextmenu', (e) => {
        const z = e.target.closest('.spZ');
        if (!z || !z.dataset.ruf || !spotMenue) { return; }
        e.preventDefault();
        spotMenue({ ruf: z.dataset.ruf, hz: Number(z.dataset.hz) }, e.clientX, e.clientY);
      });
      links.append(sp);

      // Linke Spalte und Combined wie Longpath (2026-11-30): links nur die
      // Zeigerinstrumente (STEHWELLE ueber S-METER) samt FT8 und Spots;
      // Rotor und Log wandern in den Reiter „Rotor / Log" des Combined-Panels.
      if (swrTitel) {
        const alt = swrTitel.textContent;
        swrTitel.textContent = 'Stehwelle';
        gebaut.push({ remove: () => { swrTitel.textContent = alt; } });
      }
      const rl = mk('<div id="dtRotorLog"></div>');
      comb.append(rl);
      hin(kompass, rl);
      // Rotor / Log wie RotorLogbookPanel, Form „Schmal" (Runde 34):
      // Rufzeichenzeile (Feld, QRZ, LOG, ⚙), Stationskarte, SHORT/LONG/DIST/
      // LOC, Rose, Rotorband, Rotate/LP/Stop, SENT/RCVD, „Log QSO", Status,
      // Tabelle. Es wandern die vorhandenen Elemente samt Hoerern (Rufzeichen,
      // RST, Meldung, Dupe-Zeile aus dem QSO-Blatt); gepeilt wird wie im
      // Rotorfeld (rotor_peilung:), eingetragen wie im QSO-Blatt (log_qso:).
      // Rotorband und Drehknoepfe nur, solange die Station einen Rotor meldet.
      {
        const OHNE = 'Wie am Mac — in der App ohne Funktion';
        const rufFeld = $('qsoRuf'), rstS = $('qsoRstS'), rstE = $('qsoRstE');
        const meld = $('qsoMeldung'), dupe = $('qsoDupe'), ok = $('qsoOk');
        const kopf = mk('<div class="dtRlRuf"><button type="button" class="dtRlQrz" title="Bei QRZ.com nachschlagen (neuer Reiter)">QRZ</button>' +
          '<button type="button" class="dtRlLog" title="Diesen Kontakt jetzt eintragen">LOG</button>' +
          '<button type="button" class="dtRlZahn" title="' + OHNE + '">⚙</button></div>');
        rl.prepend(kopf);
        gebaut.push(kopf);
        // ⚙ wie RotorLogbookPanel::zeigeOptionen (Runde 89). Die App zeigt
        // nur die Rose; Globus, Weltbild, Rotor setup, Locator, QRZ-Fotos
        // und das Logbuchfenster gibt es nur am Mac -- grau statt tot.
        {
          const z = kopf.querySelector('.dtRlZahn');
          z.title = 'Options: rose or globe, world image, rotor setup, your own locator, QRZ photos, the logbook';
          const g = (t, an) => ({ t, an, aus: true, tip: 'Am Mac in Longpath; in der App nicht verfügbar' });
          menueTafel(z, () => [{ kopf: 'Rotor / Log' }, { t: 'Show the rose', an: true }, g('Show the globe', false),
            g('World image…'), '-', g('Rotor setup…'), g('Your locator…'), g('Show QRZ photos', false), '-',
            g('Open logbook…')]);
        }
        if (rufFeld) {
          hin(rufFeld, kopf, kopf.firstChild);
          const altPh = rufFeld.placeholder;
          rufFeld.placeholder = 'callsign';
          gebaut.push({ remove: () => { rufFeld.placeholder = altPh; } });
        }
        const karte = mk('<div class="dtRlKarte"><div class="dtRlStation"></div></div>');
        kopf.after(karte);
        gebaut.push(karte);
        if (dupe) { hin(dupe, karte); }
        const g4 = mk('<div class="dtRlGitter">' + ['SHORT', 'LONG', 'DIST', 'LOC'].map((n) =>
          '<div><span class="caps">' + n + '</span><b data-f="' + n + '">—</b></div>').join('') + '</div>');
        karte.after(g4);
        gebaut.push(g4);
        // Rotorband 300 x 34 wie RotorBandWidget (Runde 145): Ausschnitt ±90°
        // um die Nadel (ohne Ablesung um die Station), Strahlkeil 40° in
        // Amber alpha 40, Teilung oben alle 10° (30° gross, kTextScale),
        // darunter N/E/S/W in kTextPrimary und Zahlen in kTextScale, keine
        // Zahl unter der Nadel, Station als hohles Dreieck oben (kAccent).
        const band = '<svg class="dtRlBand" viewBox="0 0 300 34" width="300" height="34">' +
          '<rect x="0.5" y="0.5" width="299" height="33" rx="6" fill="#0c0c0e" stroke="#2c2c31"/><g class="dtRlBandInhalt"></g></svg>';
        const abst = (von, nach) => ((nach - von + 540) % 360 + 360) % 360 - 180;
        let bandSchluessel = '';
        const bandZeichnen = (stand, station) => {
          const key = (stand === null ? '-' : stand.toFixed(1)) + '|' + (station === null ? '-' : station.toFixed(1));
          if (key === bandSchluessel) { return; }
          bandSchluessel = key;
          const mitteGrad = stand !== null ? stand : station !== null ? station : 0;
          const proGrad = (299 - 16) / 180, mx = 150;
          const X = (az) => mx + abst(mitteGrad, az) * proGrad;
          const sicht = (az) => Math.abs(abst(mitteGrad, az)) <= 90;
          let h = '';
          if (stand !== null) {
            h += '<rect x="' + (X(stand) - 20 * proGrad).toFixed(1) + '" y="3.5" width="' + (40 * proGrad).toFixed(1) +
              '" height="27" fill="#d8a55f" fill-opacity="' + (40 / 255).toFixed(3) + '"/>';
          }
          for (let a = 0; a < 360; a += 10) {
            if (!sicht(a)) { continue; }
            const xx = X(a).toFixed(1), gross = a % 30 === 0;
            h += '<line x1="' + xx + '" x2="' + xx + '" y1="9.5" y2="' + (gross ? 16.5 : 13.5) + '" stroke="' + (gross ? '#7e7e85' : '#2c2c31') + '"/>';
            const unter = stand !== null && Math.abs(abst(stand, a)) < 7;
            if (gross && !unter) {
              const t = a === 0 ? 'N' : a === 90 ? 'E' : a === 180 ? 'S' : a === 270 ? 'W' : String(a);
              h += '<text x="' + xx + '" y="28" text-anchor="middle" fill="' + (a % 90 === 0 ? '#dcdce1' : '#7e7e85') +
                '" font-size="9" font-family="-apple-system,system-ui,sans-serif">' + t + '</text>';
            }
          }
          if (station !== null && sicht(station)) {
            const xs = X(station);
            h += '<path d="M' + (xs - 5).toFixed(1) + ' 2.5L' + (xs + 5).toFixed(1) + ' 2.5L' + xs.toFixed(1) +
              ' 9.5Z" fill="none" stroke="#4a7ba8" stroke-width="1.2"/>';
          }
          if (stand !== null) {
            const xn = X(stand).toFixed(1);
            h += '<line class="dtRlBandNadel" x1="' + xn + '" x2="' + xn + '" y1="2.5" y2="31.5" stroke="#d8a55f" stroke-width="2"/>';
          }
          bandEl.querySelector('.dtRlBandInhalt').innerHTML = h;
        };
        const bandEl = mk('<div class="dtRlBandBox">' + band + '</div>');
        // nach der Rose einsetzen
        const roseBox = rl.querySelector('#kompassBox') || kompass;
        (roseBox && roseBox.parentNode === rl ? roseBox : g4).after(bandEl);
        gebaut.push(bandEl);
        const kn = mk('<div class="dtRotorKnoepfe"><button type="button" class="dtRlRotate">Rotate</button>' +
          '<button type="button" class="dtRlLp">LP</button></div>');
        bandEl.after(kn);
        gebaut.push(kn);
        const stop = $('rotorStop');
        if (stop) {
          hin(stop, kn);
          const altS = stop.textContent; stop.textContent = 'Stop';
          gebaut.push({ remove: () => { stop.textContent = altS; } });
        }
        const rap = mk('<div class="dtRlRapport"><span class="caps">SENT</span></div>');
        kn.after(rap);
        gebaut.push(rap);
        if (rstS) { hin(rstS, rap); }
        rap.insertAdjacentHTML('beforeend', '<span class="caps">RCVD</span>');
        if (rstE) { hin(rstE, rap); }
        // „comment“ rechts daneben, der Rest der Zeile (m_comment, Streckung 1).
        const km = $('qsoKommentar');
        if (km) { hin(km, rap); }
        const logQso = mk('<button type="button" class="dtRlLogQso">Log QSO</button>');
        rap.after(logQso);
        gebaut.push(logQso);
        if (meld) { hin(meld, rl, logQso.nextSibling); }
        const eintragen = () => { if (ok && !ok.disabled) { ok.click(); } };
        kopf.querySelector('.dtRlLog').addEventListener('click', eintragen);
        logQso.addEventListener('click', eintragen);
        kopf.querySelector('.dtRlQrz').addEventListener('click', () => {
          const r = (rufFeld && rufFeld.value || '').trim().toUpperCase();
          if (r && window.__qrz) { window.__qrz(r); }
        });
        // Peilen wie Longpaths Nachschlagen: nach einer Tipp-Pause und mit
        // Enter. Enter traegt hier NICHT ein (am Telefon schon) -- dafuer gibt
        // es LOG und „Log QSO".
        let peilUhr = null;
        const peilen = () => {
          const r = (rufFeld.value || '').trim();
          if (window.__peilen && r.length >= 3) { window.__peilen(r); }
        };
        const tipp = () => { clearTimeout(peilUhr); peilUhr = setTimeout(peilen, 700); };
        const enter = (e) => {
          if (e.key !== 'Enter' || !document.body.classList.contains('nb')) { return; }
          e.preventDefault(); e.stopImmediatePropagation();
          clearTimeout(peilUhr); peilen();
        };
        if (rufFeld) {
          rufFeld.addEventListener('input', tipp);
          rufFeld.addEventListener('keydown', enter, true);
          gebaut.push({ remove: () => { clearTimeout(peilUhr); rufFeld.removeEventListener('input', tipp); rufFeld.removeEventListener('keydown', enter, true); } });
        }
        const weg = (welcher) => [...document.querySelectorAll('#rotorPeil .ft8Dreh')][welcher];
        // Runde 151: Rechtsklick auf die Rose wie RotorLogbookPanel::buildAimMenu.
        // Ein dort gewaehltes Ziel gilt, bis das Rufzeichen sich aendert --
        // am Mac setzt das Rufzeichen das Rosenziel ebenso neu (setTargetBearing).
        let menuZiel = null, rosenZiel = null, letzteLage;
        const rosenMenue = menueTafel(roseBox || kompass, () => (window.__zielMenue ? window.__zielMenue(rosenZiel) : [])
          .map(function wandle(e) {
            if (e === '-' || !e) { return e; }
            const n = Object.assign({}, e);
            if (n.unter) { const u = n.unter; n.unter = () => u.map(wandle); }
            if (n.grad !== undefined && n.grad !== null) { const g = n.grad; n.tun = () => { menuZiel = g; }; }
            return n;
          }), { zeiger: true });
        const kontext = (e) => {
          if (!document.body.classList.contains('nb')) { return; }
          e.preventDefault(); e.stopPropagation();
          if (window.__rotorZieleFragen) { window.__rotorZieleFragen(); }
          // Die Antwort kommt nach wenigen ms; das Menue wird beim Oeffnen
          // gebaut -- also kurz warten, damit es die gelernten Ziele kennt.
          const x = e.clientX, y = e.clientY;
          setTimeout(() => rosenMenue.aufBei(x, y), 120);
        };
        const roseEl = roseBox || kompass;
        if (roseEl) {
          roseEl.addEventListener('contextmenu', kontext);
          gebaut.push({ remove: () => roseEl.removeEventListener('contextmenu', kontext) });
        }
        if (rufFeld) {
          const neu = () => { menuZiel = null; };
          rufFeld.addEventListener('input', neu);
          gebaut.push({ remove: () => rufFeld.removeEventListener('input', neu) });
        }
        kn.querySelector('.dtRlRotate').addEventListener('click', () => {
          if (menuZiel !== null && window.__zielDrehen) { window.__zielDrehen(menuZiel); return; }
          const k = weg(0);
          if (k && !k.disabled) { k.click(); } else if (!$('rotorDreh').disabled) { $('rotorDreh').click(); }
        });
        kn.querySelector('.dtRlLp').addEventListener('click', () => { const k = weg(1); if (k && !k.disabled) { k.click(); } });
        const setz = (el, t) => { if (el.textContent !== t) { el.textContent = t; } };
        const rlTakt = setInterval(() => {
          const p = window.__peilung ? window.__peilung() : null;
          const gut = p && p.grad !== undefined && !p.fehler;
          // Runde 77: Zahlen wie m_roWeite ("%1 km", ohne Tausenderpunkt)
          // und die Stationszeile wie onCallsignEdited: "<Land> · <km> km
          // (from prefix)"; ein unbekanntes Prefix laesst sie leer.
          const km = gut && p.km !== null ? Math.round(p.km) + ' km' : '';
          const st = karte.querySelector('.dtRlStation');
          // Runde 150: die Flagge davor wie setStationLine (updateFlagFor).
          const fl = p && p.quelle !== 'locator' && window.__flagge ? window.__flagge(p.ruf) : '';
          const zeile = !p || p.fehler ? ''
            : !gut ? p.ruf + ' · …'
            : p.quelle === 'locator' ? ['Locator ' + p.ruf, km].filter(Boolean).join(' · ')
            : p.land ? p.land + (km ? ' · ' + km + ' (from prefix)' : '') : km;
          setz(st, fl ? (zeile ? fl + ' ' + zeile : fl) : zeile);
          setz(g4.querySelector('[data-f="SHORT"]'), gut ? p.grad + '°' : '—');
          setz(g4.querySelector('[data-f="LONG"]'), gut ? p.lang + '°' : '—');
          setz(g4.querySelector('[data-f="DIST"]'), km || '—');
          setz(g4.querySelector('[data-f="LOC"]'), gut && p.quelle === 'locator' ? p.ruf : '—');
          const lage = window.__rotorLage ? window.__rotorLage() : null;
          const an = !!(lage && lage.an);
          if (bandEl.hidden === an) { bandEl.hidden = !an; }
          if (kn.hidden === an) { kn.hidden = !an; }
          if (an) {
            bandZeichnen(lage.stand ? lage.stand.grad : null, gut ? p.grad : null);
            const k0 = weg(0), k1 = weg(1);
            // Runde 144: Beschriftung wie RotorLogbookPanel::aktualisiereDrehknoepfe
            // ("Rotate %1°" / "%1° — blocked", "LP %1°" / "LP %1° — blocked").
            const rb = kn.querySelector('.dtRlRotate'), lb = kn.querySelector('.dtRlLp');
            // Am Mac setzt das Rufzeichen das Rosenziel auf die kurze Peilung
            // (RotorLogbookPanel.cpp:2574, setTargetBearing); ohne Station
            // gilt das im Rotorblatt gewaehlte Ziel.
            // Ein neu im Rotorblatt gewaehltes Ziel loest das Menueziel ab --
            // am Mac gibt es nur ein Rosenziel, das letzte gewinnt.
            // (Nur ein NEUES Ziel zaehlt: dass die Wahl ablaeuft, und das
            // Ziel, das Rotate selbst gesetzt hat, loesen nichts ab.)
            if (letzteLage !== undefined && lage.ziel !== null && lage.ziel !== letzteLage
                && lage.ziel !== menuZiel) { menuZiel = null; }
            letzteLage = lage.ziel;
            const rz = menuZiel !== null ? menuZiel : gut ? p.grad : lage.ziel;
            rosenZiel = rz;
            if (window.__kompassZiel) { window.__kompassZiel(rz); }
            if (rz !== null) {
              const zg = Math.round(rz);
              const zu = menuZiel === null && gut && p.kurzFrei === false;
              setz(rb, zu ? zg + '° — blocked' : 'Rotate ' + zg + '°');
              rb.title = zu ? zg + "° is outside the rotor's allowed range (Rotor setup)" : 'Turn the antenna to ' + zg + '°';
              rb.disabled = menuZiel !== null ? false : zu || !((k0 && !k0.disabled) || !$('rotorDreh').disabled);
            } else {
              setz(rb, 'Rotate'); rb.title = '';
              rb.disabled = !((k0 && !k0.disabled) || !$('rotorDreh').disabled);
            }
            if (gut) {
              const lg = Math.round(p.lang);
              const frei = p.langFrei !== false;
              setz(lb, frei ? 'LP ' + lg + '°' : 'LP ' + lg + '° — blocked');
              lb.disabled = !frei || !(k1 && !k1.disabled);
            } else { setz(lb, 'LP'); lb.disabled = true; }
          }
        }, 250);
        gebaut.push({ remove: () => { clearInterval(rlTakt); if (window.__kompassZiel) { window.__kompassZiel(null); } } });
        // Runde 152: zu niedrig -> Zeilen abwerfen wie updateCompactness
        // (Form „Schmal“). Reihenfolge m_shedOrder: Liste, Log QSO, Rapporte,
        // Karte, Raster, Rufzeichen, Status, Drehknoepfe; die Rose bleibt und
        // wird zuletzt selbst kleiner (Boden 96 wie viewStack). Gerechnet wird
        // nur aus der Hoehe, die das Feld bekommt, und gemerkten Zeilenhoehen
        // -- Abwerfen aendert sie nicht, also kein Pendeln.
        const abwurf = [log, logQso, rap, karte, g4, kopf, meld, kn];
        const merk = new Map();
        const roseSvg = () => (roseBox || kompass) && (roseBox || kompass).querySelector('svg');
        let roseHoch = 0;
        const verdichte = () => {
          if (!document.body.classList.contains('nb') || !rl.offsetParent) { return; }
          const cs = getComputedStyle(rl);
          const gap = parseFloat(cs.rowGap) || 0;
          const frei = comb.getBoundingClientRect().bottom - rl.getBoundingClientRect().top
            - parseFloat(cs.paddingTop) - parseFloat(cs.paddingBottom);
          const aussen = (el) => {
            const st = getComputedStyle(el);
            return el.getBoundingClientRect().height + (parseFloat(st.marginTop) || 0) + (parseFloat(st.marginBottom) || 0);
          };
          const hoehe = (el) => {
            if (!el.classList.contains('dtAbgeworfen') && getComputedStyle(el).display !== 'none') {
              const h = aussen(el);
              if (h > 0) { merk.set(el, h); } else { merk.delete(el); }
            }
            return merk.get(el) || 0;
          };
          const sv = roseSvg();
          if (sv && !sv.style.maxHeight) { roseHoch = Math.max(roseHoch, aussen(roseBox || kompass)); }
          // Alles, was im Feld Platz nimmt -- auch Zeilen ohne Hoehe zaehlen
          // ihren Abstand (Flex-Gap), die Rose mit ihrer vollen Groesse.
          const roseEl = roseBox || kompass;
          let fest = -gap;
          for (const k of rl.children) {
            if (abwurf.includes(k)) { continue; }
            if (getComputedStyle(k).display === 'none') { continue; }
            fest += (k === roseEl ? roseHoch : aussen(k)) + gap;
          }
          let noetig = fest;
          const hs = abwurf.map((el) => {
            const h = hoehe(el);
            const da = el.classList.contains('dtAbgeworfen') ? h > 0
              : getComputedStyle(el).display !== 'none';
            const n = da ? h + gap : 0;
            noetig += n; return n;
          });
          let weg = 0;
          while (noetig > frei + 0.5 && weg < abwurf.length) {
            noetig -= hs[weg];
            weg += 1;
          }
          abwurf.forEach((el, i) => { el.classList.toggle('dtAbgeworfen', i < weg); });
          if (sv) {
            const rest = Math.floor(frei - (noetig - roseHoch));
            const klein = noetig > frei + 0.5 ? Math.max(96, rest) + 'px' : '';
            if (sv.style.maxHeight !== klein) { sv.style.maxHeight = klein; }
          }
        };
        const beob = new ResizeObserver(() => verdichte());
        beob.observe(comb);
        const verdichtTakt = setInterval(verdichte, 500);
        gebaut.push({ remove: () => {
          beob.disconnect(); clearInterval(verdichtTakt);
          abwurf.forEach((el) => el.classList.remove('dtAbgeworfen'));
          const sv = roseSvg(); if (sv) { sv.style.maxHeight = ''; }
        } });
      }
      rl.append(log);
      const titel = comb.querySelector('.dtKopf');
      // Speicherkanaele als dritter Reiter (2026-11-30): in der linken
      // Spalte drueckten sie FT8 und Spots auf je eine Zeile zusammen.
      const mr = mk('<div id="dtSpeicher"></div>');
      comb.append(mr);
      hin(memFeld, mr);
      // TX als erster Reiter wie am Mac (2026-12-03): dort steht das
      // Sende-Applet; hier PWR und MIKROFON PRUEFEN, die vorher unter dem
      // Combined lagen.
      const tx = mk('<div id="dtTx"></div>');
      comb.append(tx);
      titel.innerHTML = '<span>Combined</span>' +
        '<button class="dtReiter" data-reiter="tx">TX</button>' +
        '<button class="dtReiter" data-reiter="rl">Rotor / Log</button>' +
        '<button class="dtReiter" data-reiter="mem" title="Speicherkanäle">Mem</button>' +
        '<button class="dtReiter an" data-reiter="rx">RX</button>';
      titel.addEventListener('click', (e) => {
        const b = e.target.closest('.dtReiter');
        if (!b) { return; }
        titel.querySelectorAll('.dtReiter').forEach((k) => k.classList.toggle('an', k === b));
        comb.classList.toggle('zeigtRl', b.dataset.reiter === 'rl');
        comb.classList.toggle('zeigtMem', b.dataset.reiter === 'mem');
        comb.classList.toggle('zeigtTx', b.dataset.reiter === 'tx');
      });
    } else {
      // Tablet quer: keine Leiste; alle Pillen als Block in der rechten Spalte,
      // das Log hinter dem LOG-Knopf im Kopf.
      const p = mk('<div class="schicht dtPnl tabPills"></div>');
      for (const id of ['bands', 'modes', 'filters', 'schritte', 'dsp']) { hin($(id), p); }
      rechts.append(p);
    }
    if (nb) {
      // Combined wie am Mac (2026-12-02, Betreiber: „fast 1:1 das gleiche wie
      // bei longpath"): Abschnitte mit Versalkopf, die Lautstaerke als erster
      // Abschnitt im Panel (am Mac: LAUTSTÄRKE · AF · MUTE). Es wandern nur
      // vorhandene Elemente samt ihren Hoerern; PWR bleibt im Reglerfeld.
      const abschnitt = (text, vor) => {
        const k = mk('<div class="caps dtAbschnitt"></div>');
        k.textContent = text;
        comb.insertBefore(k, vor);
        gebaut.push(k);
        return k;
      };
      const ersteFb = comb.querySelector('.dtFb');
      const afZeile = document.querySelector('.sliders .sl');
      // Mode-Klappliste oben im Panel wie am Mac (2026-12-03). Sie waehlt
      // ueber die Mode-Pillen oben (kein zweiter Weg) und zeigt, was dort
      // aktiv ist.
      // Kopfzeile wie am Mac (RxApplet: Scheibenknopf, Schloss, Breite):
      // „A" (die App hat eine Scheibe), das Schloss tippt LOCK an, rechts
      // daneben die Filterbreite. Gelesen, nie geschrieben.
      const sz = mk('<div class="dtSliceZeile"><span class="dtSlice" title="Slice A">A</span>' +
        // Runde 112: das Schloss als Emoji wie m_lockBtn (🔓/🔒, 13 px).
        '<button type="button" class="dtSchloss" aria-label="Frequenz sperren">\u{1F513}</button>' +
        '<span class="dtSliceFb dtW"></span></div>');
      comb.insertBefore(sz, ersteFb);
      gebaut.push(sz);
      const schloss = sz.querySelector('.dtSchloss'), szFb = sz.querySelector('.dtSliceFb');
      schloss.addEventListener('click', () => { const l = $('sperre'); if (l) { l.click(); } });
      const szTakt = setInterval(() => {
        const l = $('sperre');
        const zu = !!l && l.classList.contains('on');
        schloss.classList.toggle('an', zu);
        const zeichen = zu ? '\u{1F512}' : '\u{1F513}';
        if (schloss.textContent !== zeichen) { schloss.textContent = zeichen; }
        const fb = fbText ? fbText.textContent : '';
        if (szFb.textContent !== fb) { szFb.textContent = fb; }
      }, 250);
      gebaut.push({ remove: () => clearInterval(szTakt) });
      const modeWahl = mk('<select class="dtModeWahl" aria-label="Mode"></select>');
      comb.insertBefore(modeWahl, ersteFb);
      gebaut.push(modeWahl);
      modeWahl.addEventListener('change', () => {
        const p = [...$('modes').children].find((c) => c.textContent.trim() === modeWahl.value);
        if (p) { p.click(); }
      });
      const modeTakt = setInterval(() => {
        const pillen = [...$('modes').children].filter((c) => !c.classList.contains('more') && !c.classList.contains('mehrModi') && !c.classList.contains('digi'));
        const namen = pillen.map((c) => c.textContent.trim());
        if (modeWahl.dataset.namen !== namen.join(',')) {
          modeWahl.dataset.namen = namen.join(',');
          modeWahl.replaceChildren(...namen.map((n) => { const o = document.createElement('option'); o.textContent = n; return o; }));
        }
        const an = pillen.find((c) => c.classList.contains('on'));
        const w = an ? an.textContent.trim() : '';
        if (document.activeElement !== modeWahl && modeWahl.value !== w) { modeWahl.value = w; }
      }, 250);
      gebaut.push({ remove: () => clearInterval(modeTakt) });
      abschnitt('Lautstärke', ersteFb);
      hin(afZeile, comb, ersteFb);
      // Rauschminderung, NB und Squelch auch im Panel wie am Mac
      // (2026-12-03, Vorlage 30.11.: RAUSCHMINDERUNG · ANF, NB / SNB / APF,
      // SQL, dazu BIN in der AF-Zeile und APF neben NB). Kein zweiter Weg:
      // jeder Knopf tippt die Pille oben an, und sein Zustand wird von dort abgelesen. SNB und S-ATT fehlen, weil TCI
      // sie nicht kennt.
      const spiegel = (arten, inZeile = null) => {
        const z = inZeile || mk('<div class="dtDspZeile"></div>');
        for (const art of arten) {
          const b = document.createElement('button');
          b.type = 'button'; b.className = 'chip'; b.dataset.spiegel = art;
          b.innerHTML = '<span class="pName"></span><span class="pWert"></span>';
          b.querySelector('.pName').textContent = art.toUpperCase();
          b.onclick = () => {
            const q = $('dsp').querySelector(`[data-art="${art}"]`);
            if (q) { q.click(); }
          };
          z.append(b);
          if (inZeile) { gebaut.push(b); }   // die AF-Zeile wandert zurueck, der Knopf nicht
        }
        if (inZeile) { return; }
        comb.insertBefore(z, ersteFb);
        gebaut.push(z);
      };
      spiegel(['bin'], afZeile);
      abschnitt('Rauschminderung', ersteFb);
      // Am Mac nur ANF (RxApplet: „Die sieben NR-Knoepfe sind ausgezogen",
      // NR steht oben in der Leiste). Runde 29.
      spiegel(['anf']);
      // RX LEVELER und SNB, APF-Versatz, ATT, AUTO (Runde 124): am Mac im
      // RxApplet, ueber TCI unbekannt -- die App liest sie mit `rx_fuss:;`
      // (Longpath seit 2026-12-08) und zeigt sie; Klicks tun nichts.
      // „RX LEVELER" und „NB / SNB / APF" sind am Mac auch deutsch englisch.
      const RXOHNE = 'Wie am Mac — in der App nur angezeigt';
      abschnitt('RX Leveler', ersteFb);
      const rxlZeile = mk('<div class="dtDspZeile dtRxlZeile"><button type="button" class="chip dtRxl">RXL</button><span class="dtRxlWert">——</span></div>');
      rxlZeile.querySelector('.dtRxl').title = RXOHNE;
      comb.insertBefore(rxlZeile, ersteFb);
      gebaut.push(rxlZeile);
      abschnitt('NB / SNB / APF', ersteFb);
      spiegel(['nb', 'apf']);
      const nbZeile = comb.querySelector('[data-spiegel="nb"]').parentNode;
      nbZeile.classList.add('dtNbZeile');
      const snbKnopf = mk('<button type="button" class="chip dtSnb">SNB</button>');
      snbKnopf.title = RXOHNE;
      nbZeile.querySelector('[data-spiegel="apf"]').before(snbKnopf);
      const apfRegler = mk('<span class="dtSchieber dtApfRegler"><input type="range" min="-500" max="500" step="1" value="0" disabled><span class="dtApfWert">0 Hz</span></span>');
      apfRegler.title = RXOHNE;
      nbZeile.append(apfRegler);
      const balZiel = mk('<div class="dtBal"><span class="caps">L</span></div>');
      comb.insertBefore(balZiel, ersteFb);
      gebaut.push(balZiel);
      // Runde 24: am Mac stehen SQL und AGC ohne eigene Ueberschrift.
      abschnitt('Squelch', ersteFb).classList.add('dtOhneKopf');
      spiegel(['sql']);
      // Am Mac gibt es keinen Abschnitt FILTER: die Breite steht oben in der
      // Kopfzeile, der Schritt in der Pillenleiste. Die Zeilen bleiben im
      // Baum (fbText wird weiter gefuellt), nur unsichtbar.
      abschnitt('Filter', ersteFb).classList.add('dtFilterKopf');
      abschnitt('Regelung', comb.querySelector('.dtAgc')).classList.add('dtOhneKopf');
      // Schieber fuer SQL (neben dem Knopf) und AGC-T (unter der AGC-Zeile)
      // wie am Mac. Waehrend des Ziehens hoechstens alle 100 ms senden, beim
      // Loslassen den Endwert; angezeigt wird, was die Station meldet.
      const schieber = (art, ziel, vor, name = '') => {
        const z = mk('<label class="dtSchieber"><input type="range" step="1"><span class="dtW"></span></label>');
        if (name) { const c = document.createElement('span'); c.className = 'caps'; c.textContent = name; z.prepend(c); }
        const inp = z.querySelector('input'), wert = z.querySelector('.dtW');
        let zuletzt = 0, wartet = null, ziehen = false;
        const senden = (endgueltig) => {
          const r = regler(art), v = Math.round(Number(inp.value));
          clearTimeout(wartet);
          const jetzt = performance.now();
          if (endgueltig || jetzt - zuletzt >= 100) { zuletzt = jetzt; r.senden(v); }
          else { wartet = setTimeout(() => { zuletzt = performance.now(); r.senden(v); }, 100); }
        };
        inp.addEventListener('input', () => { ziehen = true; senden(false); });
        inp.addEventListener('change', () => { ziehen = false; senden(true); });
        ziel.insertBefore(z, vor);
        gebaut.push(z);
        return () => {
          const r = regler(art), v = r.lesen();
          z.hidden = v === null || v === undefined;
          if (z.hidden) { return; }
          if (inp.min !== String(r.min)) { inp.min = r.min; inp.max = r.max; }
          if (!ziehen && document.activeElement !== inp) { inp.value = Math.round(v); }
          const t = String(Math.round(ziehen ? Number(inp.value) : v)).replace('-', '\u2212') + r.einheit;
          if (wert.textContent !== t) { wert.textContent = t; }
        };
      };
      const sqlZeile = comb.querySelector('[data-spiegel="sql"]').parentNode;
      const sqlNach = schieber('sql', sqlZeile, null);
      // ATT-Zeile wie RxApplet (zwischen SQL und AGC): Name ATT / S-ATT /
      // A-ATT, daneben der Vorverstaerker-Eintrag oder die Stufe in dB.
      const attZeile = mk('<div class="dtAttZeile" hidden><span class="dtAttName">ATT</span><span class="dtAttWert"></span></div>');
      attZeile.title = RXOHNE;
      comb.insertBefore(attZeile, comb.querySelector('.dtAgc'));
      gebaut.push(attZeile);
      const rxFussSetzen = (e) => {
        const a = (e.detail && e.detail.args) || [];
        if (a.length < 6) { return; }
        rxlZeile.querySelector('.dtRxl').classList.toggle('on', a[1] === '1');
        // Feld 10: was RXL gerade tut (refreshRxlReadout): „+6 dB" in
        // kAmberText, „0 dB" in kTextSecondary, leer = „——".
        {
          const w = rxlZeile.querySelector('.dtRxlWert');
          const g = a.length >= 10 && a[9] !== '' ? parseInt(a[9], 10) : NaN;
          const t = Number.isFinite(g) ? (g > 0 ? '+' : g < 0 ? '\u2212' : '') + Math.abs(g) + ' dB' : '\u2014\u2014';
          if (w.textContent !== t) { w.textContent = t; }
          w.classList.toggle('misst', Number.isFinite(g) && g !== 0);
          w.classList.toggle('null', g === 0);
        }
        snbKnopf.classList.toggle('on', a[0] === '1');
        const hz = parseInt(a[2], 10) || 0;
        const inp = apfRegler.querySelector('input');
        if (inp.value !== String(hz)) { inp.value = hz; }
        apfRegler.querySelector('.dtApfWert').textContent = String(hz).replace('-', '\u2212') + ' Hz';
        attZeile.querySelector('.dtAttName').textContent = a[3] || 'ATT';
        // Feld 11: ohne Alex (Flex, HL2) zeigt RxApplet keine Antennenknoepfe
        // im Kopf; gewaehlt wird dann ueber die Pillen oben, wie am Mac.
        { const k = comb.querySelector('.dtSliceZeile'); if (k) { k.classList.toggle('ohneAnt', a.length >= 11 && a[10] === '0'); } }
        // S-ATT / A-ATT: am Mac ein Drehfeld (QSpinBox, ▲▼), ATT eine Klappliste (▾).
        attZeile.classList.toggle('stufe', /-ATT$/.test(a[3] || ''));
        attZeile.querySelector('.dtAttWert').textContent = a[4] || '';
        attZeile.hidden = !a[4];
        const au = comb.querySelector('.dtAgcAuto');
        if (au) { au.classList.toggle('on', a[5] === '1'); }
      };
      link.addEventListener('rxfuss', rxFussSetzen);
      const rxFussFragen = () => { if (link.ready) { link.send(`rx_fuss:${empfaenger()};`); } };
      link.addEventListener('ready', rxFussFragen);
      const rxFussUhr = setInterval(rxFussFragen, 3000);
      rxFussFragen();
      gebaut.push({ remove: () => { clearInterval(rxFussUhr); link.removeEventListener('rxfuss', rxFussSetzen); link.removeEventListener('ready', rxFussFragen); } });
      const agcZeile = comb.querySelector('.dtAgc');
      const agcNach = schieber('agc', comb, agcZeile.nextSibling, 'AGC-T');
      // AGC-Zeile wie am Mac (Vorlage 30.11.): Auswahl „Med ▾", daneben
      // AGC-T mit dem Wert rechts, der Schieber darunter ueber die ganze
      // Breite. Die Auswahl tippt die AGC-Pille an und liest ihren Zustand.
      {
        const agcSchieber = agcZeile.nextSibling;
        const wahl = document.createElement('select');
        wahl.className = 'dtAgcWahl';
        // Das Combined haengt hier noch nicht im Dokument: $('agc') waere
        // null und der ganze Aufbau braeche ab. Also aus der Zeile selbst.
        const agcPillen = agcZeile.querySelector('#agc');
        for (const c of (agcPillen ? agcPillen.querySelectorAll('.chip') : [])) {
          const o = document.createElement('option'); o.textContent = c.textContent.trim(); wahl.append(o);
        }
        wahl.addEventListener('change', () => {
          const c = agcPillen && [...agcPillen.querySelectorAll('.chip')].find((x) => x.textContent.trim() === wahl.value);
          if (c) { c.click(); }
        });
        agcZeile.prepend(wahl);
        gebaut.push(wahl);
        if (agcSchieber && agcSchieber.classList.contains('dtSchieber')) {
          const n = agcSchieber.querySelector('.caps'), w = agcSchieber.querySelector('.dtW');
          if (n) { agcZeile.append(n); gebaut.push(n); }
          if (w) { agcZeile.append(w); gebaut.push(w); }
          const au = mk('<button type="button" class="dtAgcAuto">AUTO</button>');
          au.title = RXOHNE;
          agcZeile.append(au); gebaut.push(au);
          agcSchieber.classList.add('dtVoll');
        }
        const agcTakt = setInterval(() => {
          // Pillen koennen spaeter kommen (Fassung des Servers): nachziehen.
          const namen = agcPillen ? [...agcPillen.querySelectorAll('.chip')].map((x) => x.textContent.trim()) : [];
          if (wahl.dataset.namen !== namen.join(',')) {
            wahl.dataset.namen = namen.join(',');
            wahl.replaceChildren(...namen.map((n) => { const o = document.createElement('option'); o.textContent = n; return o; }));
          }
          const an = agcPillen && agcPillen.querySelector('.chip.on');
          const t = an ? an.textContent.trim() : '';
          if (t && wahl.value !== t && document.activeElement !== wahl) { wahl.value = t; }
        }, 250);
        gebaut.push({ remove: () => clearInterval(agcTakt) });
      }
      comb.querySelector('[data-spiegel="nb"]').parentNode.classList.add('dtKlein');
      const balNach = schieber('bal', balZiel, null);
      balZiel.insertAdjacentHTML('beforeend', '<span class="caps">R</span>');
      const schieberTakt = setInterval(() => {
        sqlNach(); agcNach(); balNach();
        balZiel.hidden = balZiel.querySelector('.dtSchieber').hidden;   // nichts gemeldet: keine Zeile
      }, 250);
      gebaut.push({ remove: () => clearInterval(schieberTakt) });
      const takt = setInterval(() => {
        for (const b of comb.querySelectorAll('[data-spiegel]')) {
          const q = $('dsp').querySelector(`[data-art="${b.dataset.spiegel}"]`);
          if (!q) { continue; }
          b.classList.toggle('on', q.classList.contains('on'));
          // Was die Station nicht meldet, kann man nicht schalten: kein Knopf.
          const weg = q.dataset.unbekannt === '1';
          if (b.hidden !== weg) { b.hidden = weg; }
          const w = q.querySelector('.pWert'), bw = b.querySelector('.pWert');
          if (w && bw.textContent !== w.textContent) { bw.textContent = w.textContent; }
        }
      }, 250);
      gebaut.push({ remove: () => clearInterval(takt) });
    }
    hin(document.querySelector('.sliders'), (nb && comb.querySelector('#dtTx')) || rechts);
    // Antenne (2026-11-29): als Zeile in „Combined", die Leiste oben ist voll.
    // Am Notebook wie am Mac (RxApplet-Kopfzeile, Runde 29): die Antenne als
    // blauer Knopf gleich hinter dem Schloss, keine eigene Zeile.
    const szKopf = nb && comb.querySelector('.dtSliceZeile');
    if (szKopf) {
      hin($('antZeile'), szKopf, szKopf.querySelector('.dtSliceFb'));
    } else {
      const ant = mk('<div class="dtZeile dtAnt"><span class="caps">Antenne</span></div>');
      comb.insertBefore(ant, comb.querySelector('#dtVersatz'));
      hin($('antZeile'), ant);
    }
    hin($('rotorFeld'), rechts);
    hin(document.querySelector('.mikrow'), (nb && comb.querySelector('#dtTx')) || rechts);
    if (nb && comb.querySelector('#dtTx')) { txReiter(comb.querySelector('#dtTx')); }
    // Rose am Notebook mit E wie RotorDialWidget (am Telefon bleibt O).
    // Erst nach dem Aufbau: die Rose zeichnet app.js spaeter als dieses Geruest.
    if (nb) setTimeout(() => {
      if (!document.body.classList.contains('nb')) { return; }
      for (const t of document.querySelectorAll('#rotorScheibe text, #rotorKlein text')) {
        if (!['N', 'O', 'S', 'W'].includes(t.textContent)) { continue; }
        const alt = t.textContent;
        if (alt === 'O') { t.textContent = 'E'; }
        t.style.fill = '#dcdce1';   // Himmelsrichtungen kTextPrimary
        gebaut.push({ remove: () => { t.textContent = alt; t.style.fill = '#909096'; } });
      }
    }, 0);

    gitter.append(links, mitte, rechts);
    document.body.prepend(gitter);
    if (nb) { fensterKnoepfe(gitter); groessenZiehen(gitter); spaltenAnpassen(); }
    // Sendeleiste und Fusszeile bleiben, wo sie sind (fest unten).
  }

  // Fensterknoepfe wie am Mac (WindowChrome.cpp WindowTitleBar, 2026-12-03):
  // rechts in jedem Panelkopf Schloss, ⚙ (nur wo es Optionen gibt), ⤢, ↙, ✕
  // -- 16x16, 11 px, kTextPrimary #dcdce1. Die App kennt keine losen
  // Fenster; die Knoepfe sind Bild, keine Bedienung, und sagen das im Titel.
  // ── Panels schliessen und wiederholen (Runde 24) ─────────────────────────
  const zuPanels = new Map();   // Schluessel -> { el, titel }
  const panelSchluessel = (el) => el.id || [...el.classList].find((c) => c !== 'schicht' && c !== 'dtPnl') || 'panel';
  const panelTitel = (kopf) => {
    const t = (kopf.querySelector('.caps, .titel, b, span') || kopf).textContent || '';
    return t.replace(/[🔒⚙⤢⤡↙✕▸]/g, '').trim().split(/\s{2,}|\n/)[0].slice(0, 24) || 'Panel';
  };
  const schlossGemerkt = () => { try { return JSON.parse(localStorage.getItem('handfunke.schloss') || '[]'); } catch (e) { return []; } };
  const zuGemerkt = () => { try { return JSON.parse(localStorage.getItem('handfunke.zu') || '[]'); } catch (e) { return []; } };
  function panelZu(name, zu) {
    const p = zuPanels.get(name);
    if (!p) { return; }
    p.el.classList.toggle('dtZu', zu);
    if (zu) { p.el.classList.remove('dtGross'); }
    const liste = new Set(zuGemerkt());
    zu ? liste.add(name) : liste.delete(name);
    try { localStorage.setItem('handfunke.zu', JSON.stringify([...liste])); } catch (e) {}
    spaltenAnpassen();
  }
  // Leere Spalte faellt weg (Runde 25): sind alle Panels einer Seite zu,
  // waechst der Panadapter in die Flaeche wie am Mac, statt neben einem
  // leeren Streifen zu stehen. Leer heisst: kein sichtbarer Panelkopf.
  // ☰ unten links wie am Mac („Toggle container panel", MainWindow
  // eventFilter isPanelToggle): blendet die rechte Spalte aus und wieder
  // ein, der Panadapter nimmt die Flaeche. Aus: ☰ in #26262b (#3a4a5a
  // nach dem ThemeFilter), an: #c4c4ca.
  let rechtsVersteckt = false;
  function rechtsUmschalten(knopf) {
    rechtsVersteckt = !rechtsVersteckt;
    if (knopf) { knopf.classList.toggle('aus', rechtsVersteckt); }
    spaltenAnpassen();
    window.dispatchEvent(new Event('resize'));
  }
  function spaltenAnpassen() {
    const g = $('dtGitter');
    if (!g) { return; }
    g.classList.remove('ohneLinks', 'ohneRechts');
    const leer = (sel) => {
      const sp = g.querySelector(sel);
      return !!sp && ![...sp.querySelectorAll('.dtFk')].some((f) => f.offsetParent !== null);
    };
    const l = leer('#dtLinks'), r = rechtsVersteckt || leer('#dtRechts');
    g.classList.toggle('ohneLinks', l);
    g.classList.toggle('ohneRechts', r);
  }
  // „+" wie AddWidgetButton/WidgetPicker: eine Liste der geschlossenen Panels.
  function plusMenue(knopf) {
    let tafel = null;
    const zu = () => {
      if (!tafel) { return; }
      tafel.remove(); tafel = null;
      document.removeEventListener('pointerdown', daneben, true);
      document.removeEventListener('keydown', esc, true);
    };
    const daneben = (e) => { if (tafel && !tafel.contains(e.target) && e.target !== knopf) { zu(); } };
    const esc = (e) => { if (e.key === 'Escape') { zu(); } };
    knopf.addEventListener('click', (e) => {
      e.stopPropagation();
      if (tafel) { zu(); return; }
      tafel = mk('<div class="dtFlyout dtPlusMenue"></div>');
      const offen = [...zuPanels].filter(([, p]) => p.el.classList.contains('dtZu'));
      if (!offen.length) {
        tafel.append(mk('<div class="dtFlName">Alle Panels sichtbar</div>'));
      }
      offen.forEach(([name, p]) => {
        const z = mk('<b class="dtPlusEintrag"></b>');
        z.textContent = '+ ' + p.titel;
        z.addEventListener('click', () => { panelZu(name, false); zu(); });
        tafel.append(z);
      });
      document.body.append(tafel);
      const r = knopf.getBoundingClientRect();
      tafel.style.position = 'fixed';
      tafel.style.top = Math.round(r.bottom + 4) + 'px';
      tafel.style.right = Math.max(4, Math.round(window.innerWidth - r.right)) + 'px';
      document.addEventListener('pointerdown', daneben, true);
      document.addEventListener('keydown', esc, true);
    });
    gebaut.push({ remove: zu });
  }

  // Groesse ziehen wie am Mac (Martin 04.12.: „alle fenster soll man
  // natuerlich groesser und kleiner ziehen koennen"). Der Anfasser unten
  // rechts (WindowChrome ResizeGrip) war bisher nur Bild; jetzt aendert er die
  // Hoehe des Panels und -- links -- die Breite der Spalte. Die Grenzen
  // zwischen den Spalten ziehen wie der QSplitter am Mac. 🔒 sperrt den
  // Anfasser, Doppelklick stellt zurueck. Gemerkt in handfunke.masse.
  const masseGemerkt = () => { try { return JSON.parse(localStorage.getItem('handfunke.masse') || '{}') || {}; } catch (e) { return {}; } };
  const masseMerken = (m) => { try { localStorage.setItem('handfunke.masse', JSON.stringify(m)); } catch (e) {} };
  const MIN_LINKS = 200, MIN_RECHTS = 260, MIN_MITTE = 360, MIN_PANEL = 60;
  function groessenZiehen(gitter) {
    const m = masseGemerkt();
    m.h = m.h || {};
    const neuZeichnen = () => window.dispatchEvent(new Event('resize'));
    const spalteSetzen = (k, px) => {
      if (px) { gitter.style.setProperty(k === 'lb' ? '--lb' : '--rb', Math.round(px) + 'px'); }
      else { gitter.style.removeProperty(k === 'lb' ? '--lb' : '--rb'); }
    };
    spalteSetzen('lb', m.lb); spalteSetzen('rb', m.rb);
    gebaut.push({ remove: () => { spalteSetzen('lb', 0); spalteSetzen('rb', 0); gitter.style.removeProperty('cursor'); } });
    const L = () => gitter.querySelector('#dtLinks'), R = () => gitter.querySelector('#dtRechts');
    // Breite begrenzen: die Mitte behaelt immer MIN_MITTE.
    const breiteKlemmen = (k, px) => {
      const ges = gitter.getBoundingClientRect().width;
      const andere = k === 'lb' ? (R() ? R().offsetWidth : 0) : (L() ? L().offsetWidth : 0);
      const max = Math.max(k === 'lb' ? MIN_LINKS : MIN_RECHTS, ges - andere - MIN_MITTE - 12);
      return Math.min(max, Math.max(k === 'lb' ? MIN_LINKS : MIN_RECHTS, px));
    };

    // Spaltengrenzen: im 4-px-Spalt zwischen den Spalten, +-4 px Fangbereich.
    const grenze = (x, y) => {
      const l = L(), r = R();
      const in_ = (el) => el && el.offsetWidth && y >= el.getBoundingClientRect().top && y <= el.getBoundingClientRect().bottom;
      if (in_(l) && Math.abs(x - (l.getBoundingClientRect().right + 2)) <= 4) { return 'lb'; }
      if (in_(r) && Math.abs(x - (r.getBoundingClientRect().left - 2)) <= 4) { return 'rb'; }
      return null;
    };
    let zug = null;
    const bewegen = (e) => {
      if (zug) {
        const dx = e.clientX - zug.x;
        const px = breiteKlemmen(zug.k, zug.k === 'lb' ? zug.w + dx : zug.w - dx);
        m[zug.k] = Math.round(px); spalteSetzen(zug.k, px); neuZeichnen();
        return;
      }
      if (document.querySelector('.dtGross')) { return; }
      const g = grenze(e.clientX, e.clientY);
      if (g) { gitter.style.cursor = 'col-resize'; } else if (gitter.style.cursor) { gitter.style.removeProperty('cursor'); }
    };
    const runter = (e) => {
      if (e.button !== 0 || document.querySelector('.dtGross')) { return; }
      const k = grenze(e.clientX, e.clientY);
      if (!k) { return; }
      e.preventDefault(); e.stopPropagation();
      zug = { k, x: e.clientX, w: (k === 'lb' ? L() : R()).offsetWidth };
      try { gitter.setPointerCapture(e.pointerId); } catch (x) {}
    };
    const los = () => { if (zug) { zug = null; masseMerken(m); } };
    const doppel = (e) => {
      const k = grenze(e.clientX, e.clientY);
      if (!k) { return; }
      e.preventDefault(); e.stopPropagation();
      delete m[k]; spalteSetzen(k, 0); masseMerken(m); neuZeichnen();
    };
    gitter.addEventListener('pointermove', bewegen);
    gitter.addEventListener('pointerdown', runter, true);
    gitter.addEventListener('pointerup', los);
    gitter.addEventListener('pointercancel', los);
    gitter.addEventListener('dblclick', doppel, true);
    gebaut.push({ remove: () => {
      gitter.removeEventListener('pointermove', bewegen);
      gitter.removeEventListener('pointerdown', runter, true);
      gitter.removeEventListener('pointerup', los);
      gitter.removeEventListener('pointercancel', los);
      gitter.removeEventListener('dblclick', doppel, true);
    } });

    // Anfasser je Panel.
    const panels = [...gitter.querySelectorAll('#dtLinks .schicht, #dtRechts > #dtCombined')];
    for (const p of panels) {
      const key = panelSchluessel(p);
      const links = !!p.closest('#dtLinks');
      const griff = mk('<b class="dtGriff" title="Ziehen: Größe ändern · Doppelklick: zurück"></b>');
      p.append(griff);
      gebaut.push(griff);
      const hoeheSetzen = (h) => {
        if (h) { p.style.flex = '0 0 ' + Math.round(h) + 'px'; p.classList.add('dtMass'); }
        else { p.style.removeProperty('flex'); p.classList.remove('dtMass'); }
      };
      hoeheSetzen(m.h[key]);
      gebaut.push({ remove: () => hoeheSetzen(0) });
      let start = null;
      griff.addEventListener('pointerdown', (e) => {
        if (e.button !== 0 || p.classList.contains('dtFest') || p.classList.contains('dtGross')) { return; }
        e.preventDefault(); e.stopPropagation();
        start = { x: e.clientX, y: e.clientY, h: p.getBoundingClientRect().height, w: L() ? L().offsetWidth : 0 };
        try { griff.setPointerCapture(e.pointerId); } catch (x) {}
      });
      griff.addEventListener('pointermove', (e) => {
        if (!start) { return; }
        const h = Math.max(MIN_PANEL, start.h + e.clientY - start.y);
        m.h[key] = Math.round(h); hoeheSetzen(h);
        if (links) {
          const px = breiteKlemmen('lb', start.w + e.clientX - start.x);
          m.lb = Math.round(px); spalteSetzen('lb', px);
        }
        neuZeichnen();
      });
      const ende = () => { if (start) { start = null; masseMerken(m); } };
      griff.addEventListener('pointerup', ende);
      griff.addEventListener('pointercancel', ende);
      griff.addEventListener('dblclick', (e) => {
        e.preventDefault(); e.stopPropagation();
        delete m.h[key]; hoeheSetzen(0); masseMerken(m); neuZeichnen();
      });
    }
  }

  // TX-Reiter wie TxApplet am Mac (Runde 30, 2026-12-04): VORLAUF und SWR
  // als Balken, Leistung (der echte PWR-Regler), Tune und Mic, rechts MOX
  // und TUNE, darunter die Zustandsschalter und die Fusszeile. Senden ist in
  // der App gesperrt (SENDEN_FREIGABE) und die Bruecke kennt VOX/MON/LEV/EQ/
  // CFC/2-Tone/APD nicht: diese Knoepfe sind Bild und sagen das im Titel,
  // wie die Fensterknoepfe. MIKROFON PRUEFEN bleibt darunter (nur App).
  function txReiter(tx) {
    const OHNE = 'Wie am Mac — in der App ohne Funktion';
    const sl = tx.querySelector('.sliders');
    const mik = tx.querySelector('.mikrow');
    const band1 = mk('<div class="dtTxBand"><div class="dtTxMess"></div>' +
      '<div class="dtTxTasten"><button type="button" class="dtTxMox" title="Wie am Mac — Senden ist in der App gesperrt">MOX</button>' +
      '<button type="button" class="dtTxTune" title="Wie am Mac — Senden ist in der App gesperrt">TUNE</button></div></div>');
    const mess = band1.querySelector('.dtTxMess');
    const balken = (name) => {
      const z = mk('<div class="dtHg"><span class="caps"></span><span class="dtHgRinne"><i></i><u></u><s></s></span><span class="dtHgWert">—</span></div>');
      z.querySelector('.caps').textContent = name;
      mess.append(z);
      return z;
    };
    const fwd = balken('FWD'), swr = balken('SWR');
    if (sl) {
      mess.append(sl);
      const pwrCaps = sl.querySelector('#pwrTrack') && sl.querySelector('#pwrTrack').parentNode.querySelector('.caps');
      if (pwrCaps) { pwrCaps.textContent = 'Power'; gebaut.push({ remove: () => { pwrCaps.textContent = 'PWR'; } }); }
    }
    const blind = (name, wert, links) => {
      const z = mk('<div class="dtTxBlind" title="' + OHNE + '"><span class="caps"></span>' +
        '<span class="dtTxRinne"><b></b></span><span class="dtTxWert"></span></div>');
      z.querySelector('.caps').textContent = name;
      z.querySelector('.dtTxWert').textContent = wert;
      z.querySelector('b').style.left = links + '%';
      mess.append(z);
    };
    blind('Tune', '1 W', 20);      // die Bruecke stimmt immer mit 1 W ab
    // Longpath meldet seine Abstimmleistung (tune_drive = TransmitModel::
    // tunePower, W); der Regler am Mac laeuft 0..kTuneSliderMaxWatts (5).
    const tuneZeile = mess.lastElementChild;
    const tuneZeigen = () => {
      const v = link.st.tuneDrive;
      if (!Number.isFinite(v)) { return; }
      const t = v + ' W', w = tuneZeile.querySelector('.dtTxWert');
      if (w.textContent !== t) { w.textContent = t; }
      tuneZeile.querySelector('b').style.left = Math.max(0, Math.min(100, v * 20)) + '%';
    };
    blind('Mic', '0 dB', 40);      // nur am Flex, wie am Mac
    const mikZeile = mess.lastElementChild;
    tx.prepend(band1);
    gebaut.push(band1);
    const band2 = mk('<div class="dtTxSchalter"></div>');
    for (const [n, f] of [['VOX', 2], ['MON', 2], ['LEV', 2], ['EQ', 2], ['CFC', 2], ['2-Tone', 3], ['APD', 2]]) {
      const b = document.createElement('button');
      b.type = 'button'; b.textContent = n; b.title = OHNE; b.style.flex = f + ' 1 0';
      b.dataset.schalter = n;
      band2.append(b);
    }
    const zahn = document.createElement('button');
    zahn.type = 'button'; zahn.className = 'dtTxZahn'; zahn.textContent = '⚙'; zahn.title = OHNE;
    band2.append(zahn);
    band1.after(band2);
    gebaut.push(band2);
    // Fusszeile wie TxApplet: Mikrofonquelle · Profil · Sendebandbreite
    // (kTxFilterOverlayLabel), rechts SWR Prot. Die drei Angaben fragt die
    // App mit `tx_fuss:;` ab (Longpath seit 2026-12-08); ein aelteres
    // Longpath antwortet nicht, dann bleibt „PC mic · Default" stehen.
    const fuss = mk('<div class="dtTxFuss"><span class="dtTxMik">PC mic</span><i>·</i><span class="dtTxProfil">Default</span>' +
      '<i class="dtTxBreitePunkt" hidden>·</i><span class="dtTxBreite"></span>' +
      '<span class="dtTxLuecke"></span><b title="SWR-Schutz">SWR Prot</b></div>');
    band2.after(fuss);
    const fussSetzen = (e) => {
      const a = (e.detail && e.detail.args) || [];
      const mikT = (a[0] || '').trim(), profT = (a[1] || '').trim(), brT = (a[2] || '').trim();
      const setz = (sel, t) => { const el = fuss.querySelector(sel); if (el.textContent !== t) { el.textContent = t; } };
      if (mikT) { setz('.dtTxMik', mikT); }
      if (profT) { setz('.dtTxProfil', profT); }
      setz('.dtTxBreite', brT);
      fuss.querySelector('.dtTxBreitePunkt').hidden = !brT;
      // Felder 4-11 (Longpath seit 2026-12-08): VOX MON LEV EQ CFC 2-Tone
      // als 0/1 -- eingeschaltet gelb wie aktivGelb am Mac --, APD (leer =
      // die Maschine kennt es nicht, dann fehlt der Knopf wie am Mac) und
      // der Mic-Regler der Flex in dB (-20..30).
      if (a.length >= 11) {
        ['VOX', 'MON', 'LEV', 'EQ', 'CFC', '2-Tone'].forEach((n, i) => {
          band2.querySelector(`[data-schalter="${n}"]`).classList.toggle('an', a[3 + i] === '1');
        });
        const apd = band2.querySelector('[data-schalter="APD"]');
        apd.hidden = a[9] === '';
        apd.classList.toggle('an', a[9] === '1');
        // Feld 12: SWR Prot leuchtet (kSwrProtActive), wie TxApplet.
        fuss.querySelector('b').classList.toggle('an', a[11] === '1');
        const db = parseInt(a[10], 10);
        if (Number.isFinite(db)) {
          mikZeile.querySelector('.dtTxWert').textContent = db + ' dB';
          mikZeile.querySelector('b').style.left = Math.max(0, Math.min(100, (db + 20) * 2)) + '%';
        }
      }
    };
    link.addEventListener('txfuss', fussSetzen);
    const fussFragen = () => { if (link.ready) { link.send('tx_fuss:;'); } };
    link.addEventListener('ready', fussFragen);
    const fussUhr = setInterval(() => { fussFragen(); tuneZeigen(); }, 3000);
    tuneZeigen();
    fussFragen();
    gebaut.push({ remove: () => { clearInterval(fussUhr); link.removeEventListener('txfuss', fussSetzen); link.removeEventListener('ready', fussFragen); } });
    gebaut.push(fuss);
    if (mik) { fuss.after(mik); }
    // Messwerte: nur waehrend des Sendens und frisch, sonst „—" (wie das
    // SWR-Instrument). Leistung in W auf 100 W (Flex), SWR 1..3.
    // HGauge (Runde 113): Pille ueber die ganze Fuellung, Verlauf bis zur
    // Warnschwelle; Warn- und Gefahrenzone liegen als Rechtecke darueber.
    swr.style.setProperty('--gelbAb', '50%');   // 2,0 auf 1..3
    const zonen = (z, a, gelb, rot) => {
      const u = z.querySelector('u'), s = z.querySelector('s');
      const pz = (x) => (x * 100) + '%';
      u.style.left = pz(gelb); u.style.width = a > gelb ? pz(Math.min(a, rot) - gelb) : '0';
      s.style.left = pz(rot); s.style.width = a > rot ? pz(a - rot) : '0';
    };
    const malen = (z, anteil, text, rot) => {
      const a = anteil === null ? 0 : Math.max(0, Math.min(1, anteil));
      z.querySelector('i').style.width = (a * 100) + '%';
      if (z === swr) { zonen(z, a, 0.5, 0.75); }
      z.classList.toggle('rot', !!rot);
      z.classList.toggle('leer', anteil === null);
      const w = z.querySelector('.dtHgWert');
      if (w.textContent !== text) { w.textContent = text; }
    };
    const takt = setInterval(() => {
      const L = window.__link, st = L && L.st;
      const sendet = st && L.ready && (st.mox || st.tune);
      const frisch = st && performance.now() - (st.txSensorZeit || 0) < 1500;
      const p = sendet && frisch && st.txPower !== null && st.txPower !== undefined ? st.txPower : null;
      const v = sendet && frisch && st.txSwr !== null && st.txSwr >= 1 ? st.txSwr : null;
      malen(fwd, p === null ? null : p / 100, p === null ? '—' : p.toFixed(1) + ' W', false);
      malen(swr, v === null ? null : (Math.min(v, 3) - 1) / 2, v === null ? '—' : v.toFixed(1), v !== null && v >= 2.5);
    }, 250);
    gebaut.push({ remove: () => clearInterval(takt) });
  }

  function fensterKnoepfe(gitter) {
    const koepfe = gitter.querySelectorAll(
      '.dtKopf, #instrumente .kopf:not(.fuss), #ft8Kopf, .dtLogKopf, #rotorKopf');
    for (const k of koepfe) {
      if (k.id === 'dtPanKopf' || k.querySelector('.dtFk')) { continue; }
      // ⚙ nur, wer Optionen hat (Runde 88): am Mac zeigt GridCellWidget
      // den Knopf nur bei hasExtendedSettings() -- FT8, Spots und Rotor
      // haben keine, also auch hier keiner statt eines toten Knopfs.
      const ohneOpt = k.id === 'ft8Kopf' || k.id === 'rotorKopf' || k.closest('.dtSpots');
      const mitOpt = !(ohneOpt || k.id === 'dtPanFenster' || k.querySelector('.dtReiter[data-reiter], .dtReiter.an'));
      const ohne = ' title="Wie am Mac — in der App ohne Funktion"';
      const fk = mk('<span class="dtFk">' +
        '<i class="dtFkSchloss">🔓</i>' + (mitOpt ? '<i class="dtFkOpt"' + ohne + '>⚙</i>' : '') +
        '<i class="dtFkZoom" title="Groß — über die ganze Fläche">⤢</i><i' + ohne + '>↙</i><i class="dtFkZu"' + ohne + '>✕</i></span>');
      k.append(fk);
      gebaut.push(fk);
      const optK = fk.querySelector('.dtFkOpt');
      // ⚙ am BANDWIDTH FILTER (Runde 86) wie baueOptionsMenue: Passband
      // scheme -- „Like panadapter" (Vorgabe), Trennstrich, die sechs Schemata.
      if (optK && k.closest('.dtBwPnl')) {
        optK.title = 'Options — passband scheme';
        menueTafel(optK, () => {
          const w = bwMerk().schema;
          const L = ['Standard', 'FT8 amber', 'Brass (muted)', 'Teal green', 'Slate blue', 'Night'];
          const setz = (v) => { const m = bwMerk(); if (v === null) { delete m.schema; } else { m.schema = v; } bwMerken(m); };
          return [{ t: 'Passband scheme', unter: () => [
            { t: 'Like panadapter', an: !w, tun: () => setz(null), tip: 'Follow the spectrum scheme of the panadapter.' }, '-',
            ...L.map((n) => ({ t: n, an: w === n, tun: () => setz(n) }))] }];
        });
      }
      if (optK && sMeter && k.closest('.meter')) {
        optK.title = 'Options — source and peak hold';
        instrumentMenue(optK, sMeter, 'RX: Signal Avg');
      }
      // ⚙ am Log wie LogbookWindow::showOptionsMenu (Runde 88). Die App
      // haelt nur die letzten zehn Eintraege (log_last:10) -- Export,
      // Upload und Statistik gingen damit am Log vorbei, also grau.
      if (optK && k.closest('.dtLogPnl')) {
        optK.title = 'Options';
        const g = (t) => ({ t, aus: true, tip: 'Am Mac — die App kennt nur die letzten zehn Einträge' });
        menueTafel(optK, () => [{ kopf: 'File' }, g('Import ADIF…'), g('Export ADIF…'), g('Export CSV…'),
          g('Export Cabrillo…'), { kopf: 'Online' }, g('Upload to a logging service…'), g('Sync with QRZ'),
          g('SOTA…'), { kopf: 'Window' }, g('Statistics in their own window…')]);
      }
      if (optK && swrMeter && k.closest('#swrBox') && !k.classList.contains('fuss')) {
        optK.title = 'Options — source and peak hold';
        instrumentMenue(optK, swrMeter, 'TX: SWR');
      }
      // ✕ wie WindowTitleBar m_closeBtn (Runde 24): Panels der linken Spalte
      // verschwinden, „+" am Ende der Bandleiste holt sie zurueck. Seit
      // Runde 25 auch das Combined rechts (am Mac schliesst jedes Applet);
      // nur der Panadapter bleibt -- ohne ihn bleibt keine Hauptflaeche.
      const zuPanel = (k.closest('#dtLinks') && (k.closest('.schicht') || k.closest('#ft8Feld') || k.closest('#swrBox'))) ||
        k.closest('.dtBwPnl') ||
        // nur der eigene Kopf des Combined -- nicht Log/Rotor in seinen Reitern
        (k.parentElement && k.parentElement.id === 'dtCombined' && k.parentElement);
      if (zuPanel) {
        const name = panelSchluessel(zuPanel);
        const x = fk.querySelector('.dtFkZu');
        x.title = 'Schließen — „+" holt es zurück';
        x.addEventListener('click', (e) => { e.stopPropagation(); panelZu(name, true); });
        zuPanels.set(name, { el: zuPanel, titel: panelTitel(k) });
        if (zuGemerkt().includes(name)) { zuPanel.classList.add('dtZu'); }
        gebaut.push({ remove: () => zuPanel.classList.remove('dtZu') });
      }
      // ⤢ wie WindowTitleBar m_zoomBtn (2026-12-03): das Panel fuellt die
      // Arbeitsflaeche, ⤡ stellt es zurueck. Nur Darstellung, nichts wandert.
      const zoom = fk.querySelector('.dtFkZoom');
      const panel = k.closest('.dtBwPnl') || k.closest('#dtMitte') || k.closest('.schicht');
      // 🔓/🔒 wie WindowTitleBar::setLocked/applyLockVisuals (Runde 24):
      // festgestellt ist ⤢ aus („auch die volle Groesse ist eine
      // Groessenaenderung") und der Anfasser blass; ✕ bleibt wie am Mac.
      const schloss = fk.querySelector('.dtFkSchloss');
      const schlKey = (panel && panelSchluessel(panel)) || k.id || panelTitel(k);
      const schlZiel = panel || k.parentElement;
      const schlMalen = (an) => {
        schloss.textContent = an ? '🔒' : '🔓';
        schloss.title = an ? 'Festgestellt — Klick löst. Größe bleibt, wie sie ist.'
                           : 'Feststellen — dann behält das Panel seine Größe.';
        schloss.classList.toggle('an', an);
        zoom.classList.toggle('aus', an);
        if (schlZiel) { schlZiel.classList.toggle('dtFest', an); }
      };
      schlMalen(schlossGemerkt().includes(schlKey));
      schloss.addEventListener('click', (e) => {
        e.stopPropagation();
        const an = !schloss.classList.contains('an');
        const liste = new Set(schlossGemerkt());
        an ? liste.add(schlKey) : liste.delete(schlKey);
        try { localStorage.setItem('handfunke.schloss', JSON.stringify([...liste])); } catch (x) {}
        schlMalen(an);
      });
      if (schlZiel) { gebaut.push({ remove: () => schlZiel.classList.remove('dtFest') }); }
      if (panel) {
        zoom.addEventListener('click', (e) => {
          e.stopPropagation();
          if (zoom.classList.contains('aus') && !panel.classList.contains('dtGross')) { return; }
          const an = !panel.classList.contains('dtGross');
          document.querySelectorAll('.dtGross').forEach((p) => {
            p.classList.remove('dtGross'); p.style.removeProperty('--gross-top');
            const z = p.querySelector('.dtFkZoom'); if (z) { z.textContent = '⤢'; }
          });
          if (an) {
            const r = (gitter.querySelector('#dtLinks') || gitter).getBoundingClientRect();
            panel.style.setProperty('--gross-top', Math.round(r.top) + 'px');
            panel.classList.add('dtGross');
            zoom.textContent = '⤡'; zoom.title = 'Zurück';
          } else { zoom.title = 'Groß — über die ganze Fläche'; }
        });
        gebaut.push({ remove: () => { panel.classList.remove('dtGross'); panel.style.removeProperty('--gross-top'); } });
      }
    }
  }

  function aufraeumen() {
    // Rueckwaerts: was zuletzt wanderte, kommt zuerst zurueck.
    for (const [el, ph] of [...platz].reverse()) {
      if (ph.parentNode) { ph.parentNode.replaceChild(el, ph); }
    }
    platz.clear();
    zuPanels.clear();
    gebaut.forEach((g) => g.remove());
    gebaut = [];
    logZeilen = fbText = spotKoerper = null;
    document.body.classList.remove('dt', 'tab', 'tabHoch', 'tabQuer', 'nb', 'hq');
  }

  function umschalten() {
    const neu = welcher();
    if (neu === modus) { return; }
    aufraeumen();
    modus = neu;
    if (modus === 'handy') { return; }
    if (modus === 'handyQuer') {
      // Nichts wandert: dieselbe Seite, alles ausser Kopf, Frequenz und Bild
      // ausgeblendet (stil.css, body.hq). Hochkant ist alles wieder da.
      document.body.classList.add('hq');
      window.dispatchEvent(new Event('resize'));
      return;
    }
    if (modus === 'tabHoch') {
      document.body.classList.add('tab', 'tabHoch');
      bauenHoch();
    } else {
      document.body.classList.add('dt', modus === 'notebook' ? 'nb' : 'tab');
      if (modus === 'tabQuer') { document.body.classList.add('tabQuer'); }
      bauenRaster(modus === 'notebook');
      logHolen();
    }
    window.dispatchEvent(new Event('resize'));
  }
  for (const mq of [mqT, mqN, mqH, mqQ]) { mq.addEventListener('change', umschalten); }

  const esc = (t) => String(t).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
  const alter = (s) => (s < 60 ? s + ' s' : s < 3600 ? Math.round(s / 60) + ' min' : Math.round(s / 3600) + ' h');

  // Werte, die das Raster zusaetzlich zeigt. Gelesen, nie geschrieben.
  setInterval(() => {
    if (!fbText && !spotKoerper) { return; }
    const f = document.querySelector('#filters .chip.on');
    // Stellt der Mac eine Breite ohne passende Pille ein, steht hier die
    // gemeldete Breite selbst.
    const fl = (link.st.filter && link.st.filter[0]) || [];
    const breite = Math.abs((fl[1] || 0) - (fl[0] || 0));
    const fbNeu = f ? f.textContent.trim()
      : breite ? (breite >= 1000 ? (breite / 1000).toFixed(2).replace(/0$/, '') + 'k' : breite + ' Hz') : '—';
    if (fbText && fbText.textContent !== fbNeu) { fbText.textContent = fbNeu; }
    const uhr = document.getElementById('dtUhr');
    if (uhr) {
      const t = new Date().toISOString().slice(11, 19) + ' UTC';
      if (uhr.textContent !== t) { uhr.textContent = t; }
      const g = document.getElementById('dtGeraet');
      const geraet = link.st.device || '';
      if (g.textContent !== geraet) { g.textContent = geraet; }
      const an = (id, w) => { const e = document.getElementById(id); if (e) { e.classList.toggle('an', !!w); } };
      an('dtMox', link.st.mox); an('dtTune', link.st.tune);
      // VOX, PS und TNF wie die Fussleiste am Mac (2026-12-08): aus
      // tx_fuss_ist (VOX Feld 4, PS Feld 13) und rx_fuss_ist (TNF Feld 8,
      // Kerben Feld 9). Ohne diese Meldungen (aeltere Station) bleibt es,
      // wie es war.
      const txF = link.st.txFuss, rxF = link.st.rxFuss;
      if (txF && txF.length >= 13) { an('dtVox', txF[3] === '1'); an('dtPs', txF[12] === '1'); }
      if (rxF && rxF.length >= 9) {
        const tnf = document.querySelector('footer .dtTnf');
        if (tnf) {
          const ein = rxF[7] === '1', kerben = parseInt(rxF[8], 10) || 0;
          tnf.classList.toggle('aus', !ein && kerben === 0);
          tnf.classList.toggle('umgangen', !ein && kerben > 0);
        }
      }
      // Geraetekasten: an = Messing (kNetzEin), verbindet = kTxKeyBottom,
      // aus = Schiefer. Name wie am Mac in Mono, darunter der Zustand.
      const stb = document.getElementById('dtStation');
      if (stb) {
        const wsz = link.ws && link.ws.readyState;
        const zust = link.ready ? 'an' : wsz === 0 ? 'verbindet' : 'aus';
        if (stb.dataset.z !== zust) { stb.dataset.z = zust; }
        const nm = link.st.device || (link.ready ? 'Station' : 'Station');
        const zt = link.ready ? 'on' : wsz === 0 ? 'connecting…' : 'off';
        const en = document.getElementById('dtStName'), ez = document.getElementById('dtStZust');
        if (en.textContent !== nm) { en.textContent = nm; }
        // Runde 92: eine Warnung der App (keine Daten, nur Rauschen, Ton
        // stockt) steht in der zweiten Zeile des Kastens -- dort, wo der Mac
        // „on · <Geraet>" fuehrt --, in Messing. Ohne Warnung nur „on".
        const warn = ['fussStatus', 'fussBild', 'fussTon'].map((i) => document.getElementById(i))
          .find((e) => e && e.classList.contains('warn') && e.textContent.trim());
        const ztw = warn ? zt + ' · ' + warn.textContent.trim().replace(/^◆\s*/, '') : zt;
        if (ez.textContent !== ztw) { ez.textContent = ztw; }
        ez.classList.toggle('warn', !!warn);
        // Runde 92: die Zustandszeile der App steht am Notebook nicht mehr
        // in der Leiste (der Mac hat dort nur Luft), sondern ganz im Hinweis
        // des Kastens.
        const hw = ['fussStatus', 'fussBild', 'fussTon'].map((i) => { const e = document.getElementById(i); return e ? e.textContent.trim() : ''; })
          .filter((t) => t && t !== '—').join('\n');
        if (stb.title !== hw) { stb.title = hw; }
      }
      const np = document.getElementById('dtNetzPunkt');
      if (np) {
        // stateDotColor: verbunden gruen pulsierend, verbindend blau,
        // abgerissen messing, getrennt grau.
        const puls = Math.floor(Date.now() / 600) % 2 === 0;
        const ws = link.ws && link.ws.readyState;
        const farbe = link.ready ? (puls ? '#6fa384' : '#33684c')
          : ws === 0 ? (puls ? '#4a7ba8' : '#2a4560')
          : link.st.device ? (puls ? '#c2924f' : '#6b5426')
          : '#4a4a52';
        if (np.dataset.f !== farbe) { np.dataset.f = farbe; np.style.background = farbe; }
        const r = link.rate || {};
        // Zwei Stellen statt einer: die App braucht 0,03 bis 0,2 Mbps, mit einer
        // Stelle stuende dauerhaft 0.0 da (Abweichung vom Mac, der I/Q in Mbps fuehrt).
        const mb = (bps) => ((bps || 0) * 8 / 1e6).toFixed(2) + ' Mbps';
        const auf = '▲ ' + mb(r.ausBps), ab = '▼ ' + mb(r.einBps);
        const ea = document.getElementById('dtNetzAuf'), eb = document.getElementById('dtNetzAb');
        if (ea.textContent !== auf) { ea.textContent = auf; }
        // Laufzeit: alle 2 s ein ping; ohne Antwort seit 6 s wieder „— ms"
        // (Longpath selbst kennt den Befehl nicht und schweigt).
        if (link.ready && Date.now() - netzPingZeit > 2000) {
          netzPingZeit = Date.now(); link.send('ping:' + netzPingZeit);
        }
        const em = document.querySelector('.dtNetzMs');
        const rl = link.st.rttListe, frischR = link.ready && link.st.rttZeit && Date.now() - link.st.rttZeit < 6000;
        const ms = frischR && rl && rl.length ? Math.round(rl.reduce((x, y) => x + y, 0) / rl.length) : -1;
        const mt = ms < 0 ? '— ms' : ms + ' ms';
        // rttColor: unter 50 gruen, unter 150 Messing, darueber dunkles Messing.
        const mf = ms < 0 ? '#5c5c60' : ms < 50 ? '#6fa384' : ms < 150 ? '#c2924f' : '#a8853f';
        if (em && em.textContent !== mt) { em.textContent = mt; }
        if (em && em.style.color !== mf) { em.style.color = mf; }
        if (eb.textContent !== ab) { eb.textContent = ab; }
      }
      const tw = document.getElementById('dtTciW');
      const tt = link.ready ? 'On' : 'Off';
      if (tw && tw.textContent !== tt) { tw.textContent = tt; tw.classList.toggle('an', link.ready); }
      const pa = document.getElementById('dtPa'), pw = document.getElementById('dtPaW');
      if (pa && pw) {
        const st = link.st, frisch = link.ready && st.paZeit && Date.now() - st.paZeit < 5000;
        const teile = [];
        if (frisch && st.paVolt != null) { teile.push(st.paVolt.toFixed(1) + 'V'); }
        if (frisch && st.paTemp != null) { teile.push(st.paTemp.toFixed(1) + '°C'); }
        const pt = teile.join(' ');
        pa.hidden = !pt;
        if (pw.textContent !== pt) { pw.textContent = pt; }
      }
      // „20°C" hinter dem Geraetenamen wie DeviceTemperatureStrip am Mac: ganze Grad,
      // die Zahl bleibt stehen, bis die Messung mehr als 0,75 Grad abweicht.
      const tk = document.getElementById('dtTemp');
      if (tk) {
        const st = link.st, frisch = link.ready && st.paZeit && Date.now() - st.paZeit < 5000;
        if (!frisch || st.paTemp == null) { tk.hidden = true; kopfGrad = null; }
        else {
          if (kopfGrad === null || Math.abs(st.paTemp - kopfGrad) > 0.75) { kopfGrad = Math.round(st.paTemp); }
          // Der Geraetename steht schon links daneben; nur die Zahl, sonst
          // stuende „FLEX-8400 FLEX 20°C" da.
          const b = tk.querySelector('b'), w = kopfGrad + '°C';
          if (b.textContent !== w) { b.textContent = w; }
          tk.hidden = false;
        }
      }
    }
    const ph = document.getElementById('dtPanHz');
    if (ph) {
      const d = link.st.dds && link.st.dds[0];
      const t = d ? (d / 1e6).toFixed(6) + ' MHz' : '—';
      if (ph.textContent !== t) { ph.textContent = t; }
    }
    const s = document.getElementById('dtSchr');
    if (s) { const hz = schrittHz(); s.textContent = hz === 1000 ? '1 kHz' : hz + ' Hz'; }
    // Log spiegeln: die Zeilen der Logliste, ohne eigene Abfrage-Logik.
    const quelle = document.getElementById('logListe');
    if (quelle && logZeilen) {
      let neu;
      if (document.body.classList.contains('nb')) {
        // Wie die Tabelle der letzten Kontakte im RotorLogbookPanel (Runde
        // 32): Kopf UTC · Freq · Call · Band · Mode, hoechstens 12 Zeilen,
        // leer nur der Kopf. Die App kennt keine Frequenz: „—".
        const reihen = [...quelle.children].filter((k) => k.dataset && k.dataset.ruf).slice(0, 12);
        neu = '<table class="dtLogTab"><thead><tr><th>UTC</th><th>Freq</th><th>Call</th><th>Band</th><th>Mode</th></tr></thead><tbody>' +
          reihen.map((k) => '<tr data-k="' + esc((k.dataset.utc || '') + '|' + k.dataset.ruf) + '"' +
            (logWahl === (k.dataset.utc || '') + '|' + k.dataset.ruf ? ' class="gewaehlt"' : '') + '><td class="m">' + esc(k.dataset.utc || '—') + '</td><td class="m">' + esc(k.dataset.freq || '—') + '</td><td class="c">' +
            esc(k.dataset.ruf) + '</td><td>' + esc(k.dataset.band) + '</td><td>' + esc(k.dataset.mode) + '</td></tr>').join('') +
          '</tbody></table>';
      } else {
        const zeilen = [...quelle.children].slice(0, 8).map((k) => (k.children.length ? [...k.children].map((c) => c.textContent.trim()).filter(Boolean).join('  ') : k.textContent.trim())).filter(Boolean);
        neu = zeilen.length ? zeilen.map((t) => '<div class="dtLogZ">' + esc(t) + '</div>').join('') : '<div class="dtKlein">noch keine Einträge</div>';
      }
      if (logZeilen.innerHTML !== neu) { logZeilen.innerHTML = neu; }
    }
    if (spotKoerper) {
      // Notebook: neueste oben wie die Spot List (setSortingEnabled ohne
      // sortByColumn -> Spalte 0 = Time, Qt-Vorgabe absteigend). Telefon
      // und Tablet bleiben nach Frequenz.
      const nbTab = document.body.classList.contains('nb');
      const liste = [...spots()].sort(nbTab
        ? (a, b) => (a.alterSek || 0) - (b.alterSek || 0) || a.hz - b.hz
        : (a, b) => a.hz - b.hz);
      // Das Alter in spotZeilen gilt fuer den Augenblick des Abrufs; von
      // dort zurueckrechnen, sonst kroeche die Uhrzeit bis zum naechsten
      // Abruf mit der Uhr nach vorn.
      const uhr = (sek) => { const d = new Date(spotAbrufMs - (sek || 0) * 1000);
        return String(d.getUTCHours()).padStart(2, '0') + ':' + String(d.getUTCMinutes()).padStart(2, '0'); };
      // Notebook (Runde 37): wie „Spot List" im SpotHub (SpotTableModel):
      // Time HH:mm · Freq (kHz) mit einer Stelle, rechtsbuendig · DX Call ·
      // Mode · Source, Tabellenstil wie die Log-Tabelle (tableStyle). Die
      // Zeit ist aus dem Alter zurueckgerechnet, mehr liefert spot_zeile nicht.
      const neu = document.body.classList.contains('nb')
        // Runde 108: leer nur der Kopf wie die leere Spot List am Mac (und
        // wie die Log-Tabelle hier), kein deutscher Ersatztext.
        ? ('<table class="dtLogTab dtSpotTab"><thead><tr><th>Time</th><th class="r">Freq (kHz)</th><th>DX Call</th><th>Mode</th><th>Source</th></tr></thead><tbody>' +
          liste.map((z) => `<tr class="spZ${spotWahl === z.ruf + '@' + z.hz ? ' gewaehlt' : ''}" data-hz="${z.hz}" data-ruf="${esc(z.ruf)}"><td class="m">${uhr(z.alterSek)}</td><td class="m r">${(z.hz / 1000).toFixed(1)}</td>` +
            `<td class="c">${esc(z.ruf)}</td><td>${esc(z.mode)}</td><td>${esc(z.quelle)}</td></tr>`).join('') + '</tbody></table>')
        : liste.length ? liste.map((z) => `<div class="spZ" role="listitem" data-hz="${z.hz}"><b>${esc(z.ruf)}</b>` +
        `<span class="f">${(z.hz / 1e6).toFixed(4)}</span><span class="m">${esc(z.mode)}</span>` +
        `<span class="q">${esc(z.quelle)}</span><span class="a">${alter(z.alterSek || 0)}</span></div>`).join('')
        : '<div class="dtKlein">keine Spots im Ausschnitt</div>';
      if (spotKoerper.innerHTML !== neu) { spotKoerper.innerHTML = neu; }
      const n = document.getElementById('dtSpotZahl');
      if (n) { n.textContent = liste.length ? String(liste.length) : ''; }
    }
  }, 500);

  link.addEventListener('ready', () => { if (logZeilen) { logHolen(); } });
  umschalten();
}
