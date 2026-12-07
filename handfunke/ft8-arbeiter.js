// Worker fuer ft8-lokal.js: dekodiert ein Fenster abseits des Hauptfadens,
// damit Wasserfall und Ton nicht stocken (2026-12-07).
import { decodeFt8 } from './ft8-dekoder.js';

self.onmessage = (e) => {
  const { proben, modus, dial, grenze, versatzMs } = e.data || {};
  let funde = [];
  const t0 = performance.now();
  try { funde = decodeFt8(proben, modus); } catch (err) { funde = []; }
  self.postMessage({ funde, modus, dial, grenze, versatzMs, ms: Math.round(performance.now() - t0) });
};

// Erst melden, wenn das Modul (mit dem Dekoder) geladen ist.
self.postMessage({ bereit: true });
