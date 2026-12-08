// Schritte fuer webkit-sonde (pruefe-webkit.sh): verbinden, FT8 waehlen,
// pruefen, dass gezeichnet wird, keine Fehler fallen und -- mit Signal --
// FT8 dekodiert. Gibt eine Zeile je Pruefung zurueck.
const warte = (ms) => new Promise((r) => setTimeout(r, ms));
const q = new URLSearchParams(location.search);
if (!localStorage.getItem('handfunke.adresse')) {
  localStorage.setItem('handfunke.adresse', '127.0.0.1:' + q.get('att'));
  location.reload();
  return 'neu geladen';
}
const zeilen = [];
const pruefe = (name, ok, text = '') => zeilen.push(`${ok ? '  ok   ' : '  FEHLT'} ${name}${text ? ': ' + text : ''}`);
await warte(2500);
// FT8 steht nur im Notebook-Layout als eigener Knopf; schmal (Tablet,
// Telefon) gibt es ihn nicht -- dann ohne Moduswechsel weiter.
const ft8Knopf = [...document.querySelectorAll('#modes .chip')].find((c) => c.textContent === 'FT8');
if (ft8Knopf) { ft8Knopf.click(); } else { zeilen.push('  --    kein FT8-Knopf in dieser Breite, Modus bleibt'); }
await warte(3000);
let n = 0; const t0 = performance.now();
await new Promise((ok) => { const f = () => { n++; if (performance.now() - t0 < 1000) { requestAnimationFrame(f); } else { ok(); } }; requestAnimationFrame(f); setTimeout(ok, 2000); });
pruefe('Seite sichtbar, requestAnimationFrame laeuft', n > 20, `${n}/s ${document.visibilityState}`);
for (const id of ['pan', 'wf']) {
  const c = document.getElementById(id);
  const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data;
  let bunt = 0; for (let i = 0; i < d.length; i += 4 * 97) { if (d[i] + d[i + 1] + d[i + 2] > 30) { bunt++; } }
  pruefe(`#${id} gezeichnet`, bunt > 50, String(bunt));
}
pruefe('Worker und AudioDecoder da', typeof Worker === 'function' && typeof AudioDecoder === 'function');
// Runde 116: ohne TON EIN nie Ton. Klicks irgendwo (Seite, Kopf, Modus)
// duerfen keinen AudioContext bauen und kein <audio> starten.
document.body.click();
document.dispatchEvent(new Event('touchend'));
for (const el of [...document.querySelectorAll('#modes .chip, .dtReiter')].slice(0, 6)) { if (el.id !== 'tonAn' && !el.classList.contains('dtTon')) { el.click(); } }
await warte(800);
const still = document.getElementById('stillhalter');
pruefe('ohne TON EIN kein Ton', !window.__audioCtx && (!still || still.paused),
  `ctx ${window.__audioCtx ? window.__audioCtx.state : 'keiner'}, stillhalter ${still ? (still.paused ? 'steht' : 'spielt') : 'fehlt'}`);
// Gegenprobe: TON EIN baut die Kette.
const tonKnopf = document.getElementById('tonAn');
if (tonKnopf) { tonKnopf.click(); await warte(1500); }
pruefe('TON EIN baut den Ton', !!window.__audioCtx, window.__audioCtx ? window.__audioCtx.state : 'keiner');
// Runde 117/118: die Pillen New grid / My freq gegen die Attrappe
// (Felder 13/14: JA1QRS und W1AW neues Grid, Sendeton 1600).
const sicht = document.querySelector('#ft8Sicht');
if (sicht && document.body.classList.contains('nb') && q.get('ft8') !== '1') {
  let n0 = 0; const t2 = Date.now();
  while (Date.now() - t2 < 15000 && !(n0 = document.querySelectorAll('#ft8Liste .ft8Z').length)) { await warte(500); }
  const rufe = () => [...document.querySelectorAll('#ft8Liste .ft8Z')].map((z) => z.dataset.ruf).sort().join(' ');
  const pille = (w) => { const b = sicht.querySelector(`[data-sicht="${w}"]`); if (b) { b.click(); } return !!b; };
  pruefe('FT8-Liste gefuellt', n0 > 0, String(n0));
  const zahlT = (document.getElementById('ft8Zahl') || {}).textContent || '';
  const zm = zahlT.replace(/\u00a0/g, ' ').match(/^(\d+) decodes \u00b7 (\d+) last$/);
  pruefe('Fundzahl wie Ft8Applet („N decodes · M last")', !!zm && +zm[2] >= 1 && +zm[2] <= +zm[1], zahlT);
  pruefe('Pille New grid da', pille('grid'));
  await warte(300);
  pruefe('New grid: Grid + an mich', rufe() === 'DL3XYZ JA1QRS W1AW', rufe());
  const ja = document.querySelector('#ft8Liste .ft8Z[data-ruf="W1AW"]'); // JA1QRS ist auch neues Land: Land vor Grid
  pruefe('neues Grid blau', !!ja && getComputedStyle(ja).color === 'rgb(74, 123, 168)', ja ? getComputedStyle(ja).color : 'fehlt');
  pruefe('Pille My freq da', pille('freq'));
  await warte(300);
  pruefe('My freq: 50 Hz um 1600 + an mich', rufe() === 'DL3XYZ OK1ABC', rufe());
  pille('alles'); await warte(300);
  const jaN = document.querySelector('#ft8Liste .ft8Z[data-ruf="JA1QRS"] .ft8N');
  pruefe('Land hinter der Nachricht (Feld 15)', !!jaN && /^CQ JA1QRS PM95 {7}Japan$/.test(jaN.textContent), jaN ? JSON.stringify(jaN.textContent) : 'fehlt');
  pruefe('All zeigt wieder alle', document.querySelectorAll('#ft8Liste .ft8Z').length === n0);
  // ft8_fund (Longpath 2026-12-08): jede Dekodierung eine Zeile wie die
  // Fundliste -- JA1QRS dreimal (CQ, Rapport, RR73), aelteste oben, UTC
  // genau der Periodenbeginn.
  const jaZ = [...document.querySelectorAll('#ft8Liste .ft8Z[data-ruf="JA1QRS"] .ft8N')].map((n) => n.textContent.trim().split(/ {2,}/)[0]);
  pruefe('Verlauf je Station (ft8_fund)', jaZ.join('|') === 'CQ JA1QRS PM95|DL1BBB JA1QRS -12|DL1BBB JA1QRS RR73', jaZ.join('|'));
  const uz = [...document.querySelectorAll('#ft8Liste .ft8Z .ft8U')].map((u) => u.textContent);
  { let st = document.querySelector('#ft8Status'); const t3 = Date.now();
    while (Date.now() - t3 < 5000 && st && st.hidden) { await warte(300); }
    pruefe('Statuszeile wie Ft8Applet (ft8_status)', !!st && !st.hidden && st.textContent === 'h\u00f6rt', st ? JSON.stringify(st.textContent) : 'fehlt'); }
  { const an = [...document.querySelectorAll('#ft8Proto .chip.on')].map((b) => b.textContent).join();
    const oben = document.querySelector('#modes .chip.digi.on');
    pruefe('FT8/FT4/FT2 im Kopf, das laufende eingerastet', !!oben && an === oben.textContent, an + ' / oben ' + (oben ? oben.textContent : '-')); }
  { const cv = document.querySelector('#ft8Wf'), kn = document.querySelector('#ft8WfKnopf');
    pruefe('FT8-Wasserfall da, Knopf an (Vorgabe wie Ft8/Wasserfall)', !!cv && !cv.hidden && cv.clientHeight >= 80 && kn && kn.classList.contains('on'),
      cv ? cv.clientWidth + 'x' + cv.clientHeight : 'fehlt');
    if (kn) { kn.click(); await warte(200); }
    pruefe('Waterfall aus blendet den Streifen aus', !!cv && cv.hidden);
    if (kn) { kn.click(); await warte(200); } }
  { const pa = document.querySelector('#ft8Passes'), inp = pa && pa.querySelector('input');
    pruefe('Passes wie am Mac (Feld 3)', !!pa && !pa.hidden && inp.value === '2', inp ? inp.value : 'fehlt');
    if (inp) { inp.value = '3'; inp.dispatchEvent(new Event('change')); inp.blur(); }
    const t4 = Date.now(); while (Date.now() - t4 < 5000 && document.querySelector('#ft8Passes input').value !== '3') { await warte(300); }
    await warte(2500);
    pruefe('Passes 3 kommt von Longpath zurueck', document.querySelector('#ft8Passes input').value === '3'); }
  { const st = document.querySelector('#ft8Anzahl');
    pruefe('Kopf zaehlt Stationen, nicht Zeilen', !!st && /^5 Stationen$/.test(st.textContent), st ? st.textContent : 'fehlt'); }
  const uhr = document.querySelector('#ft8Uhr');
  pruefe('Uhrwarnung im Normalfall aus (Ft8Uhrversatz)', !!uhr && uhr.hidden, uhr ? JSON.stringify(uhr.textContent) : 'fehlt');
  pruefe('UTC auf Periodenbeginn', uz.length > 0 && uz.every((u) => /^\d{4}(00|15|30|45)$/.test(u)) && uz.join() === [...uz].sort().join(), uz.join(' '));
  // Clear leert bis zur juengsten gezeigten Periode (Strom).
  document.querySelector('#ft8Leeren').click(); await warte(300);
  pruefe('Clear leert die Fundliste', document.querySelectorAll('#ft8Liste .ft8Z').length === 0, String(document.querySelectorAll('#ft8Liste .ft8Z').length));
}
// Runde 122: TX-Fusszeile aus tx_fuss_ist (Attrappe: SSB Contest, 2.8k BW).
const fussEl = document.querySelector('.dtTxFuss');
if (fussEl) {
  const t3 = Date.now();
  while (Date.now() - t3 < 8000 && !fussEl.querySelector('.dtTxBreite').textContent) { await warte(300); }
  const ft = [...fussEl.querySelectorAll('span,b')].map((x) => x.textContent).filter(Boolean).join('|');
  pruefe('TX-Fuss wie TxApplet', ft === 'PC mic|SSB Contest|100-2900 Hz · 2.8k BW|SWR Prot', ft);
  const br = fussEl.querySelector('.dtTxBreite');
  pruefe('Bandbreite in kTxFilterOverlayLabel', getComputedStyle(br).color === 'rgb(194, 146, 79)', getComputedStyle(br).color);
  const an = [...document.querySelectorAll('.dtTxSchalter button.an')].map((x) => x.textContent).join(' ');
  pruefe('TX-Schalter wie Longpath (VOX, LEV, APD an)', an === 'VOX LEV APD', an);
  const lev = document.querySelector('.dtTxSchalter button.an');
  pruefe('eingeschaltet aktivGelb', !!lev && getComputedStyle(lev).color === 'rgb(23, 19, 10)', lev ? getComputedStyle(lev).color : 'fehlt');
  const swrB = document.querySelector('.dtTxFuss b');
  pruefe('SWR Prot leuchtet (Feld 12)', !!swrB && getComputedStyle(swrB).color === 'rgb(194, 146, 79)', swrB ? getComputedStyle(swrB).color : 'fehlt');
  const mikW = [...document.querySelectorAll('.dtTxBlind')].map((x) => x.textContent).join('|');
  pruefe('Mic-Regler der Flex 6 dB', /Mic6 dB/.test(mikW), mikW);
  const t6 = Date.now();
  while (Date.now() - t6 < 5000 && !/Tune10 W/.test([...document.querySelectorAll('.dtTxBlind')].map((x) => x.textContent).join('|'))) { await warte(300); }
  const tuneW = [...document.querySelectorAll('.dtTxBlind')].map((x) => x.textContent).join('|');
  pruefe('Tune aus tune_drive (Attrappe 10 W)', /Tune10 W/.test(tuneW), tuneW);
}
// Runde 124: RX-Reiter aus rx_fuss_ist (Attrappe: SNB an, APF +120 Hz, ATT 0dB).
if (document.querySelector('.dtSnb')) {
  const t4 = Date.now();
  while (Date.now() - t4 < 8000 && !document.querySelector('.dtSnb.on')) { await warte(300); }
  pruefe('SNB an wie Longpath', !!document.querySelector('.dtSnb.on'));
  pruefe('RXL an', !!document.querySelector('.dtRxl.on'));
  const antK = document.querySelector('.dtSliceZeile .antZeile');
  pruefe('Antennen im RX-Kopf (Feld 11 = 1)', !!antK && getComputedStyle(antK).display !== 'none', antK ? getComputedStyle(antK).display : 'fehlt');
  const rxlW = document.querySelector('.dtRxlWert');
  pruefe('RXL-Messwert +6 dB bernstein', !!rxlW && rxlW.textContent === '+6 dB' && getComputedStyle(rxlW).color === 'rgb(216, 165, 95)', rxlW ? rxlW.textContent + ' ' + getComputedStyle(rxlW).color : 'fehlt');
  const apfT = (document.querySelector('.dtApfWert') || {}).textContent;
  pruefe('APF-Versatz 120 Hz', apfT === '120 Hz', apfT);
  const attT = [...document.querySelectorAll('.dtAttZeile span')].map((x) => x.textContent).join('|');
  pruefe('ATT-Zeile', attT === 'ATT|0dB', attT);
  pruefe('AUTO da, aus', !!document.querySelector('.dtAgcAuto') && !document.querySelector('.dtAgcAuto.on'));
  await warte(500);
  const agcI = document.querySelector('.dtAgc ~ .dtSchieber input, .dtSchieber.dtVoll input');
  const agcW = () => (document.querySelector('.dtAgc .dtW') || {}).textContent;
  pruefe('AGC-T wie RxApplet (-160..0, -20)', !!agcI && agcI.min === '-160' && agcW() === '\u221220', `${agcI && agcI.min} ${agcW()}`);
  if (agcI) { agcI.value = '-55'; agcI.dispatchEvent(new Event('change')); }
  const t5 = Date.now();
  while (Date.now() - t5 < 6000 && agcW() !== '\u221255') { await warte(300); }
  pruefe('AGC-T setzt ueber agc_t', agcW() === '\u221255', agcW());
}
// Fussleiste wie am Mac: VOX an (Feld 4), PS aus, TNF aus mit 2 Kerben = bernstein durchgestrichen.
if (document.querySelector('footer .dtTnf')) {
  const t7 = Date.now();
  while (Date.now() - t7 < 5000 && !document.querySelector('footer .dtTnf.umgangen')) { await warte(300); }
  pruefe('Fussleiste VOX an', !!document.querySelector('#dtVox.an'));
  pruefe('Fussleiste PS aus', !document.querySelector('#dtPs.an'));
  const tnf = document.querySelector('footer .dtTnf');
  const st = tnf && getComputedStyle(tnf);
  pruefe('TNF aus mit Kerben: bernstein, durchgestrichen', !!st && st.color === 'rgb(168, 133, 63)' && /line-through/.test(st.textDecorationLine || st.textDecoration), st ? st.color + ' ' + (st.textDecorationLine || st.textDecoration) : 'fehlt');
}
if (q.get('ft8') === '1') {
  const t1 = Date.now(); let zahl = 0;
  while (Date.now() - t1 < 100000 && !zahl) {
    await warte(1000);
    zahl = document.querySelectorAll('#ft8Liste .ft8Z').length;
  }
  pruefe('FT8 dekodiert', zahl > 0, `${zahl} Zeilen nach ${Math.round((Date.now() - t1) / 1000)} s`);
}
pruefe('keine Fehler', !(window.__fehler || []).length, JSON.stringify((window.__fehler || []).slice(0, 5)));
return zeilen.join('\n');
