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
