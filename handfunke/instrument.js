// Die Zeigerinstrumente von Longpath, fuer die App.
//
// Kein eigener Entwurf: Geometrie, Teilung, Verlaeufe und Farben stammen aus
// Martins Vorlage ~/Downloads/zeiger-verfeinert.html (Stand 2026-08-17), nach
// der auch NeedleInstrument/InstrumentPainter am Mac gebaut sind
// (src/gui/instruments/): Bogen von 168 Grad nach 12 Grad, Rille mit Schatten,
// auslaufender Sektor bis zum Zeiger, Glut am Drehpunkt, Zeiger mit heller
// Kante, rote Schwelle als harte Kante. Skalen aus ReadingSource.cpp:
// S-Meter 0..9 gleichmaessig und darueber gestaucht (S9 bei 0,66), SWR 1..3
// mit Schwelle 2,5. Der Rotor-Kompass folgt RotatorItem.cpp (Punkte alle
// 10 Grad, grosse Punkte alle 45 Grad, Himmelsrichtungen aussen).
//
// Neu ist nur die Fassung fuer kleine Flaechen: weniger, groessere Beschriftung.

const NS = 'http://www.w3.org/2000/svg';
// face = kTextScale #7e7e85 (Teilung und Zahlen, InstrumentPainter::paintTicks),
// inset = kButtonBg #1a1a1e (die Rille, paintTrough) -- am Mac gemessen 06.12.
const C = { face: '#7e7e85', arc: '#2c2c31', meas: '#d8a55f', dim: '#6b5630',
            danger: '#a86b6d', inset: '#1a1a1e' };
// QColor::lighter(135) der Zeigerfarben (HSV: V * 1,35, ueber 255 geht es
// von der Saettigung ab) -- die helle Kante auf der Zeigerflanke.
const HELL = { '#d8a55f': '#ffd295', '#a86b6d': '#e39093', '#7e7e85': '#aaaab4' };
const el = (t, a) => { const e = document.createElementNS(NS, t);
  for (const k in a) { e.setAttribute(k, a[k]); } return e; };

// Mass der Vorlage
const CX = 260, CY = 168, R = 148, W = 13, D0 = 168, D1 = 12;
/** Haltezeit der Spitze, wie PeakHold::kMediumMs am Mac. */
export const SPITZE_HALTEN_MS = 3000;
export const ZEIGER_VIEWBOX = '96 8 328 172';

/** dBm -> S-Einheiten (S9 = -73 dBm, 6 dB je Stufe, darueber 10 dB). */
export const sEinheiten = (dbm) => (dbm <= -73 ? (dbm + 127) / 6 : 9 + (dbm + 73) / 10);
/** S-Einheiten als Text wie am Mac: S7, S9, S9+20. */
export const sText = (s) => (s <= 9 ? 'S' + Math.max(0, Math.round(s)) : 'S9+' + Math.round((s - 9) * 10));
const sigFrac = (s) => (s <= 9 ? (s / 9) * 0.66 : 0.66 + ((s - 9) / 6) * 0.34);

export const SIG_KLEIN = {
  threshold: null, frac: sigFrac,
  ticks: [[1, '1'], [5, '5'], [9, '9'], [13, '+40']],
  minor: [2, 3, 4, 6, 7, 8, 10, 11, 12, 14, 15], label: 26,
  // Volle Teilung wie am Mac (ReadingSource.cpp, S-Meter): ab 900 px Breite.
  voll: { ticks: [[1, '1'], [3, '3'], [5, '5'], [7, '7'], [9, '9'], [11, '+20'], [13, '+40'], [15, '+60']],
          minor: [2, 4, 6, 8, 10, 12, 14] },
};
export const SWR_KLEIN = {
  threshold: 2.5, frac: (v) => (v - 1) / 2,
  ticks: [[1, '1'], [2, '2'], [3, '3']],
  minor: [1.25, 1.5, 1.75, 2.25, 2.5, 2.75], label: 26,
  // Volle Teilung wie am Mac (ReadingSource.cpp, TX: SWR).
  voll: { ticks: [[1, '1'], [1.5, '1.5'], [2, '2'], [2.5, '2.5'], [3, '3']],
          minor: [1.25, 1.75, 2.25, 2.75] },
};

// ── Groesse wie am Mac (2026-12-04) ─────────────────────────────────────
// Betreiber: „die armaturen (stehwelle und swr) sind auch noch anders".
// Am Mac waechst der Bogen mit dem Panel (NeedleInstrument::paintEvent):
// Radius = min((Breite - 12) / (2 sin 78° + Rille), (Hoehe - 6) /
// (1 + Rille/2 + 22/148)), Drehpunkt 22/148 Radius ueber der Unterkante.
// In einem breiten Panel reicht der Bogen so fast ueber die ganze Breite;
// die App zeigte ihn fest 150 px breit. Am Notebook jetzt dieselben
// Raender als viewBox und das Bild so breit wie das Panel; die
// Skalenzahlen bleiben 9 px wie dort (paintTicks), wachsen also nicht mit.
const MAC_RILLE = W / R, MAC_DREH = 22 / 148;
const MAC_BREITE = R * (2 * Math.sin((D0 - D1) / 2 * Math.PI / 180) + MAC_RILLE) + 12;
const MAC_HOEHE = R * (1 + MAC_RILLE / 2 + MAC_DREH) + 6;
const MAC_VIEWBOX = [CX - MAC_BREITE / 2, CY + R * MAC_DREH - MAC_HOEHE, MAC_BREITE, MAC_HOEHE]
  .map((z) => z.toFixed(1)).join(' ');
const macBeobachter = typeof ResizeObserver === 'function' ? new ResizeObserver((eintraege) => {
  for (const e of eintraege) {
    const svg = e.target, nb = document.body.classList.contains('nb');
    const vb = nb ? MAC_VIEWBOX : ZEIGER_VIEWBOX;
    if (svg.getAttribute('viewBox') !== vb) { svg.setAttribute('viewBox', vb); }
    // 9 px Menlo wie monoFont(kFontCaption) am Mac. Das SVG skaliert mit
    // min(Breite, Hoehe) (preserveAspectRatio meet) -- vorher rechnete das
    // nur mit der Breite, und in der flachen Zelle wurden es 7,5 px.
    // Die gezeichnete Box, nicht contentRect: Safari meldet fuer ein <svg>
    // im ResizeObserver andere Masse als es zeichnet -- die Ziffern standen
    // dort mit rund 14 statt 9 px auf dem Bogen (Martins Bild 07.12., Chrome
    // war richtig).
    const r = svg.getBoundingClientRect();
    const b = r.width || e.contentRect.width, h = r.height || e.contentRect.height;
    const mass = h > 0 ? Math.min(b / MAC_BREITE, h / MAC_HOEHE) : b / MAC_BREITE;
    if (nb && mass > 0) { svg.style.setProperty('--tl', (9 / mass).toFixed(2) + 'px'); }
    else { svg.style.removeProperty('--tl'); }
  }
}) : null;
function macGroesse(svg) { if (macBeobachter) { macBeobachter.observe(svg); } }

/** Baut ein Zeigerinstrument in das svg; gibt update(wert|null) zurueck. */
export function zeiger(svg, cfg, kennung) {
  svg.setAttribute('viewBox', ZEIGER_VIEWBOX);
  macGroesse(svg);
  svg.replaceChildren();
  const pt = (r, d) => { const a = d * Math.PI / 180; return [CX + Math.cos(a) * r, CY - Math.sin(a) * r]; };
  const deg = (v) => D0 + (D1 - D0) * cfg.frac(v);
  const arc = (r, d0, d1) => { const p0 = pt(r, d0), p1 = pt(r, d1);
    return `M ${p0[0].toFixed(1)} ${p0[1].toFixed(1)} A ${r} ${r} 0 0 1 ${p1[0].toFixed(1)} ${p1[1].toFixed(1)}`; };
  const sector = (ro, ri, d0, d1) => { const a = pt(ro, d0), b = pt(ro, d1), c = pt(ri, d1), d = pt(ri, d0);
    return `M ${a[0].toFixed(1)} ${a[1].toFixed(1)} A ${ro} ${ro} 0 0 1 ${b[0].toFixed(1)} ${b[1].toFixed(1)} L ${c[0].toFixed(1)} ${c[1].toFixed(1)} A ${ri} ${ri} 0 0 0 ${d[0].toFixed(1)} ${d[1].toFixed(1)} Z`; };
  const defs = el('defs', {}); svg.appendChild(defs);
  const grad = (id, col, o1, o2, o3) => { const g = el('radialGradient', { id: kennung + id, cx: CX, cy: CY, r: R - W / 2 - 2, gradientUnits: 'userSpaceOnUse' });
    g.appendChild(el('stop', { offset: '0.18', 'stop-color': col, 'stop-opacity': '0' }));
    g.appendChild(el('stop', { offset: '0.72', 'stop-color': col, 'stop-opacity': o2 }));
    g.appendChild(el('stop', { offset: '1', 'stop-color': col, 'stop-opacity': o3 })); defs.appendChild(g); };
  grad('fade', C.meas, 0, '.10', '.26'); grad('fadeD', C.danger, 0, '.12', '.30');
  // Die Lampe hinter der Scheibe (NeedleInstrument::paintBacklight): ein
  // Halbkreis 0..180 Grad mit Radius 1,15 R, gerade Unterkante auf Hoehe des
  // Drehpunkts, in der Messfarbe 0,13 -> 0,05 (bei 0,55) -> 0. Ohne Messwert
  // Staerke 0,85. Sie fehlte in der App -- dort lag nur die kleine Glut, und
  // die Scheibe lief spitz zum Drehpunkt statt flach (07.12., Martin:
  // „S-Meter und Stehwelle sehen nach wie vor anders aus").
  const lampeVerlauf = (id, col) => { const g = el('radialGradient', { id: kennung + id, cx: CX, cy: CY, r: R * 1.15, gradientUnits: 'userSpaceOnUse' });
    g.appendChild(el('stop', { offset: '0', 'stop-color': col, 'stop-opacity': '.13' }));
    g.appendChild(el('stop', { offset: '0.55', 'stop-color': col, 'stop-opacity': '.05' }));
    g.appendChild(el('stop', { offset: '1', 'stop-color': col, 'stop-opacity': '0' })); defs.appendChild(g); };
  lampeVerlauf('lampe', C.meas); lampeVerlauf('lampeD', C.danger);
  const RL = R * 1.15;
  const lampe = el('path', { d: `M ${CX - RL} ${CY} A ${RL} ${RL} 0 0 1 ${CX + RL} ${CY} Z`, fill: `url(#${kennung}lampe)`, opacity: '.85' });
  svg.appendChild(lampe);
  // Die Glut am Drehpunkt (InstrumentPainter::paintGlow, Intensitaet 0,30,
  // Mitte 0,30 * 0,05/0,16), nur MIT Messwert.
  const glutVerlauf = (id, col) => { const g = el('radialGradient', { id: kennung + id, cx: CX, cy: CY, r: R * 0.62, gradientUnits: 'userSpaceOnUse' });
    g.appendChild(el('stop', { offset: '0', 'stop-color': col, 'stop-opacity': '.30' }));
    g.appendChild(el('stop', { offset: '0.55', 'stop-color': col, 'stop-opacity': '.094' }));
    g.appendChild(el('stop', { offset: '1', 'stop-color': col, 'stop-opacity': '0' })); defs.appendChild(g); };
  glutVerlauf('glow', C.meas); glutVerlauf('glowD', C.danger);
  const glow = el('path', { d: sector(R * 0.62, 0, D0, D1), fill: `url(#${kennung}glow)`, visibility: 'hidden' }); svg.appendChild(glow);
  svg.appendChild(el('path', { d: arc(R, D0, D1), fill: 'none', stroke: C.inset, 'stroke-width': W }));
  svg.appendChild(el('path', { d: arc(R + W / 2 - 1.1, D0, D1), fill: 'none', stroke: '#000', 'stroke-width': 2.2, opacity: '.75' }));
  // Kein eingefaerbter Bereich ab der Schwelle -- am Mac auf Wunsch des
  // Betreibers entfernt (InstrumentPainter.cpp, 2026-08-23: „dieses jeweilige
  // ende bitte immer weg"). Es bleibt eine duenne Schwellenmarke; was warnt,
  // ist der Zeiger, wenn er dort ankommt.
  // Auch die duenne Schwellenmarke zeichnet der Mac nicht (paintTrough laesst
  // thresholdFraction ungenutzt); LIM steht nur in der Fusszeile.
  svg.appendChild(el('path', { d: arc(R, D0, D1), fill: 'none', stroke: C.arc, 'stroke-width': 1 }));
  const fill = el('path', { fill: `url(#${kennung}fade)` }); svg.appendChild(fill);
  // Zwei Teilungen, wenn es eine volle gibt: die knappe fuers Telefon
  // (Klasse tlK), die volle wie am Mac (tlV). Welche sichtbar ist, sagt
  // stil.css nach der Fassung (body.nb) -- kein Neubau beim Umschalten.
  // Die volle Teilung (tlV, Notebook) nach InstrumentPainter::paintTicks:
  // Abstand 1, Hauptstrich 8 lang / 1.2 breit, Nebenstrich 4 / 1.0 bei 55 %,
  // Zahl 22 innerhalb der Rille, mittig auf dem Anker (ascent/2). Die knappe
  // fuers Telefon (tlK) behaelt ihre groesseren Masse.
  const teilung = (ticks, minor, klasse) => {
    const mac = klasse === 'tlV';
    const [lH, bH, lN, bN, ab] = mac ? [8, 1.2, 4, 1.0, 22] : [10, 2, 4, 1.2, 28];
    const g = el('g', klasse ? { class: klasse } : {}); svg.appendChild(g);
    minor.forEach((v) => { const a = deg(v), p1 = pt(R - W / 2 - 1, a), p2 = pt(R - W / 2 - 1 - lN, a);
      g.appendChild(el('line', { x1: p1[0].toFixed(1), y1: p1[1].toFixed(1), x2: p2[0].toFixed(1), y2: p2[1].toFixed(1), stroke: C.face, 'stroke-width': bN, opacity: '.55' })); });
    ticks.forEach((t) => { const a = deg(t[0]), p1 = pt(R - W / 2 - 1, a), p2 = pt(R - W / 2 - 1 - lH, a), lp = pt(R - W / 2 - ab, a);
      g.appendChild(el('line', { x1: p1[0].toFixed(1), y1: p1[1].toFixed(1), x2: p2[0].toFixed(1), y2: p2[1].toFixed(1), stroke: C.face, 'stroke-width': bH }));
      const tx = el('text', mac
        ? { x: lp[0].toFixed(1), y: lp[1].toFixed(1), 'dominant-baseline': 'central', fill: C.face, 'font-size': cfg.label,
            'font-family': 'Menlo,ui-monospace,monospace', 'text-anchor': 'middle' }
        : { x: lp[0].toFixed(1), y: (lp[1] + cfg.label * 0.35).toFixed(1), fill: C.face, 'font-size': cfg.label,
            'font-family': 'Menlo,ui-monospace,monospace', 'text-anchor': 'middle' });
      tx.textContent = t[1]; g.appendChild(tx); });
  };
  teilung(cfg.ticks, cfg.minor, cfg.voll ? 'tlK' : '');
  if (cfg.voll) { teilung(cfg.voll.ticks, cfg.voll.minor, 'tlV'); }
  // Zeiger wie InstrumentPainter::paintNeedle: 2,2 breit, runde Enden, von
  // 10 bis knapp unter die Rille; die Kante 1,4 breit in lighter(135) der
  // Zeigerfarbe, um (2,2 - 1,4)/2 zur Seite der hoeheren Werte versetzt, ab 24.
  const edge = el('line', { stroke: HELL[C.meas], 'stroke-width': 1.4, 'stroke-linecap': 'round' });
  const needle = el('line', { stroke: C.meas, 'stroke-width': 2.2, 'stroke-linecap': 'round' });
  // Nachlaufzeiger wie am Mac (InstrumentPainter.cpp paintPeakNeedle):
  // kurzer Strich am aeusseren Rand, 13 Einheiten lang, 2 breit, matt
  // (kAmberDim, Deckkraft 0,6). Haltezeit wie PeakHold.h: 3 s, kein
  // Abklingen -- nach der Haltezeit faellt die Spitze auf den Messwert.
  const spitzeStrich = el('line', { stroke: C.dim, 'stroke-width': 2, 'stroke-linecap': 'round', opacity: '.6', visibility: 'hidden' });
  svg.appendChild(spitzeStrich);
  svg.appendChild(edge); svg.appendChild(needle);
  // Nabe wie paintHub: Radius 5, Strich 1 in kAmberDim, Fuellung kTitleGradBot.
  svg.appendChild(el('circle', { cx: CX, cy: CY, r: 5, fill: '#141417', stroke: C.dim, 'stroke-width': 1 }));
  const setzeZeiger = (a, col, kante) => {
    const n0 = pt(10, a), n1 = pt(R - W / 2 - 3, a);
    needle.setAttribute('x1', n0[0].toFixed(2)); needle.setAttribute('y1', n0[1].toFixed(2));
    needle.setAttribute('x2', n1[0].toFixed(2)); needle.setAttribute('y2', n1[1].toFixed(2)); needle.setAttribute('stroke', col);
    const o = pt(0.4, a - 90), dx = o[0] - CX, dy = o[1] - CY;
    const e0 = pt(24, a), e1 = pt(R - W / 2 - 3, a);
    edge.setAttribute('x1', (e0[0] + dx).toFixed(2)); edge.setAttribute('y1', (e0[1] + dy).toFixed(2));
    edge.setAttribute('x2', (e1[0] + dx).toFixed(2)); edge.setAttribute('y2', (e1[1] + dy).toFixed(2)); edge.setAttribute('stroke', kante);
  };
  let pk = null, pkZeit = 0, letzter = null;
  // Einstellbar wie InstrumentApplet „Peak hold": Show, Hold 1/3/8 s, Reset.
  let haltenMs = SPITZE_HALTEN_MS, spitzeZeigen = true;
  const update = (v, offline = false) => {
    letzter = (v === null || v === undefined || isNaN(v)) ? null : v;
    if (v === null || v === undefined || isNaN(v)) {          // ohne Messung nur das Zifferblatt
      fill.setAttribute('d', ''); spitzeStrich.setAttribute('visibility', 'hidden'); pk = null;   // wie PeakHold::forget()
      glow.setAttribute('visibility', 'hidden');
      lampe.setAttribute('fill', `url(#${kennung}lampe)`); lampe.setAttribute('opacity', '.85');
      // Ohne Funkgeraet ruht der Zeiger am Anschlag, matt (0,30, kTextScale);
      // verbunden, aber ohne Messwert bleibt er weg (NeedleInstrument::paintInto).
      if (offline) {
        setzeZeiger(D0, C.face, HELL[C.face]);
        for (const e of [needle, edge]) { e.removeAttribute('visibility'); e.setAttribute('opacity', '.3'); }
      } else { needle.setAttribute('visibility', 'hidden'); edge.setAttribute('visibility', 'hidden'); }
      return;
    }
    needle.removeAttribute('opacity'); edge.removeAttribute('opacity');
    const jetzt = performance.now();
    if (pk === null || v >= pk || jetzt - pkZeit > haltenMs) { pk = v; pkZeit = jetzt; }
    if (spitzeZeigen && pk > v) {
      const ap = deg(pk), r0 = R - W / 2 - 3, q0 = pt(r0 - 13, ap), q1 = pt(r0, ap);
      spitzeStrich.setAttribute('x1', q0[0].toFixed(1)); spitzeStrich.setAttribute('y1', q0[1].toFixed(1));
      spitzeStrich.setAttribute('x2', q1[0].toFixed(1)); spitzeStrich.setAttribute('y2', q1[1].toFixed(1));
      spitzeStrich.removeAttribute('visibility');
    } else { spitzeStrich.setAttribute('visibility', 'hidden'); }
    needle.removeAttribute('visibility'); edge.removeAttribute('visibility');
    const a = deg(v), over = cfg.threshold != null && v > cfg.threshold, col = over ? C.danger : C.meas;
    fill.setAttribute('d', sector(R - W / 2 - 2, 12, D0, a));
    fill.setAttribute('fill', `url(#${kennung}${over ? 'fadeD' : 'fade'})`);
    glow.removeAttribute('visibility'); glow.setAttribute('fill', `url(#${kennung}${over ? 'glowD' : 'glow'})`);
    lampe.setAttribute('fill', `url(#${kennung}${over ? 'lampeD' : 'lampe'})`); lampe.setAttribute('opacity', '1');
    setzeZeiger(a, col, HELL[col]);
  };
  /** Die gehaltene Spitze (null ohne Messung) -- fuer „PK" in der Fusszeile. */
  update.spitze = () => (spitzeZeigen ? pk : null);
  update.halten = (ms) => { haltenMs = ms; };
  update.zeigen = (an) => { spitzeZeigen = !!an; if (!an) { spitzeStrich.setAttribute('visibility', 'hidden'); } };
  /** Reset wie PeakHold::reset(current): zurueck auf den Messwert. */
  update.zuruecksetzen = () => { pk = letzter; pkZeit = performance.now(); spitzeStrich.setAttribute('visibility', 'hidden'); };
  return update;
}

/**
 * Kleiner Rotor-Kompass fuer die Instrumentenzeile, in der Sprache des
 * S-Meters (Entwurf A vom 2026-11-26): dieselbe Rille mit Schatten, Teilung
 * aussen innen angesetzt, Bernstein-Glut, Zeiger mit heller Kante, Nabe.
 * Baut das ganze svg; gibt update(grad|null, alt) zurueck.
 */
export function kompassRund(svg, kennung) {
  const KR = 92, KW = 12;
  svg.setAttribute('viewBox', '-118 -118 236 236');
  svg.replaceChildren();
  const pt = (r, d) => { const a = (d - 90) * Math.PI / 180; return [Math.cos(a) * r, Math.sin(a) * r]; };
  const linie = (p1, p2, a) => el('line', { x1: p1[0].toFixed(1), y1: p1[1].toFixed(1), x2: p2[0].toFixed(1), y2: p2[1].toFixed(1), ...a });
  const defs = el('defs', {}); svg.appendChild(defs);
  const gg = el('radialGradient', { id: kennung + 'glow', cx: 0, cy: 0, r: KR * 0.9, gradientUnits: 'userSpaceOnUse' });
  gg.appendChild(el('stop', { offset: '0', 'stop-color': C.meas, 'stop-opacity': '.14' }));
  gg.appendChild(el('stop', { offset: '0.6', 'stop-color': C.meas, 'stop-opacity': '.04' }));
  gg.appendChild(el('stop', { offset: '1', 'stop-color': C.meas, 'stop-opacity': '0' })); defs.appendChild(gg);
  const glow = el('circle', { cx: 0, cy: 0, r: KR - KW / 2 - 2, fill: `url(#${kennung}glow)` }); svg.appendChild(glow);
  svg.appendChild(el('circle', { cx: 0, cy: 0, r: KR, fill: 'none', stroke: C.inset, 'stroke-width': KW }));
  svg.appendChild(el('circle', { cx: 0, cy: 0, r: KR + KW / 2 - 1.1, fill: 'none', stroke: '#000', 'stroke-width': 2.2, opacity: '.75' }));
  svg.appendChild(el('circle', { cx: 0, cy: 0, r: KR, fill: 'none', stroke: C.arc, 'stroke-width': 1 }));
  for (let d = 0; d < 360; d += 10) {
    const gross = d % 90 === 0, mittel = d % 30 === 0;
    svg.appendChild(linie(pt(KR - KW / 2 - 1, d), pt(KR - KW / 2 - (gross ? 12 : mittel ? 8 : 5), d),
      { stroke: C.face, 'stroke-width': gross ? 2.2 : 1.2, opacity: gross || mittel ? '1' : '.55' }));
  }
  for (const [t, d] of [['N', 0], ['O', 90], ['S', 180], ['W', 270]]) {
    const p = pt(KR - KW / 2 - 30, d);
    const x = el('text', { x: p[0].toFixed(1), y: (p[1] + 11).toFixed(1), 'text-anchor': 'middle' });
    // Inline, weil .ring text{} in stil.css die Attribute ueberstimmt.
    x.setAttribute('style', 'fill:#909096;font:600 32px Menlo,ui-monospace,monospace');
    x.textContent = t; svg.appendChild(x);
  }
  const edge = el('line', { stroke: C.meas, 'stroke-width': 1.8, opacity: '.75' });
  const needle = el('line', { stroke: C.meas, 'stroke-width': 3.6, 'stroke-linecap': 'round', x1: 0, y1: 0 });
  // Runde 144: Ziel wie RotorDialWidget (kTarget = kAccent #4a7ba8,
  // gestrichelt, 0,90 lang, 2,4 breit; Dreieck am Ring 9 tief, 4,5 breit;
  // am Ziel -- innerhalb 3° -- nur das Dreieck, gruen kArrived #6fa384).
  const zStrich = el('line', { stroke: '#4a7ba8', 'stroke-width': 2.4, 'stroke-dasharray': '6 4', x1: 0, y1: 0, visibility: 'hidden' });
  const zMarke = el('path', { fill: '#4a7ba8', d: 'M0 0', visibility: 'hidden' });
  svg.appendChild(zMarke); svg.appendChild(zStrich);
  svg.appendChild(edge); svg.appendChild(needle);
  svg.appendChild(el('circle', { cx: 0, cy: 0, r: 7, fill: '#15151a', stroke: C.dim, 'stroke-width': 1.4 }));
  let stand = null, ziel = null;
  const zielZeichnen = () => {
    if (ziel === null) { zStrich.setAttribute('visibility', 'hidden'); zMarke.setAttribute('visibility', 'hidden'); return; }
    const d = ((ziel - (stand === null ? ziel + 180 : stand)) % 360 + 540) % 360 - 180;
    const amZiel = Math.abs(d) <= 3;
    const r = KR - KW / 2, rand = pt(r, ziel), a1 = pt(r - 9, ziel - 4.5 / (r - 9) * 180 / Math.PI),
      a2 = pt(r - 9, ziel + 4.5 / (r - 9) * 180 / Math.PI);
    zMarke.setAttribute('d', `M${rand[0].toFixed(1)} ${rand[1].toFixed(1)}L${a1[0].toFixed(1)} ${a1[1].toFixed(1)}L${a2[0].toFixed(1)} ${a2[1].toFixed(1)}Z`);
    zMarke.setAttribute('fill', amZiel ? '#6fa384' : '#4a7ba8');
    zMarke.removeAttribute('visibility');
    const e = pt(r * 0.90, ziel);
    zStrich.setAttribute('x2', e[0].toFixed(1)); zStrich.setAttribute('y2', e[1].toFixed(1));
    zStrich.setAttribute('visibility', amZiel ? 'hidden' : 'visible');
  };
  const zeichne = (grad, alt) => {
    stand = (grad === null || grad === undefined || isNaN(grad)) ? null : grad;
    zielZeichnen();
    if (grad === null || grad === undefined || isNaN(grad)) {
      needle.setAttribute('visibility', 'hidden'); edge.setAttribute('visibility', 'hidden');
      glow.setAttribute('opacity', '.55'); return;
    }
    needle.removeAttribute('visibility'); edge.removeAttribute('visibility');
    const col = alt ? C.dim : C.meas;                       // veralteter Stand: gedaempft
    glow.setAttribute('opacity', alt ? '.55' : '1');
    const n1 = pt(KR - KW / 2 - 3, grad), e0 = pt(18, grad);
    needle.setAttribute('x2', n1[0].toFixed(1)); needle.setAttribute('y2', n1[1].toFixed(1)); needle.setAttribute('stroke', col);
    edge.setAttribute('x1', e0[0].toFixed(1)); edge.setAttribute('y1', e0[1].toFixed(1));
    edge.setAttribute('x2', n1[0].toFixed(1)); edge.setAttribute('y2', n1[1].toFixed(1)); edge.setAttribute('stroke', col);
  };
  zeichne.ziel = (z) => {
    const neu = (z === null || z === undefined || isNaN(z)) ? null : ((z % 360) + 360) % 360;
    if (neu === ziel) { return; }
    ziel = neu; zielZeichnen();
  };
  return zeichne;
}
