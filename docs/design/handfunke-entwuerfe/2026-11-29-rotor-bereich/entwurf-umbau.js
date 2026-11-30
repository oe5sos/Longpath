(async () => {
  const w = (t) => new Promise((r) => setTimeout(r, t));
  const $ = (i) => document.getElementById(i);
  const V = window.__V, BLATT = window.__BLATT;
  const st = document.createElement('style'); document.head.appendChild(st);
  const mk = (h) => { const d = document.createElement('div'); d.innerHTML = h.trim(); return d.firstElementChild; };
  const dt = document.body.classList.contains('dt');
  // SWR/PWR/ALC als drei gleiche Zeilen (Versal links, Wertchip rechts)
  const WERTE = `#swrSvg{display:none!important}
    #swrBox .kopf,#swrBox .kopf.fuss{margin:0!important;align-self:stretch;width:auto}
    #instrumente .kopf{align-self:stretch}
    #instrumente .meter{display:flex!important;flex-direction:column}
    #instrumente .meter .ring{margin:auto!important}`;
  let css = '';
  if (V === 'A') {
    // drei Spalten: S-Meter | Messwerte gestapelt | Kompass gross
    css = WERTE + `
      #instrumente{display:grid!important;grid-template-columns:1fr 96px 1.3fr;gap:8px}
      #swrBox{display:flex!important;flex-direction:column;justify-content:space-around}
      #kompassBox #rotorKlein{max-width:${dt ? 170 : 140}px!important;width:100%}
      #instrumente .meter .ring,#gaugeSvg{max-width:${dt ? 160 : 140}px!important}`;
  }
  if (V === 'B') {
    // zwei Rundinstrumente gleich gross, Messzeile darunter
    css = WERTE + `
      #instrumente{display:grid!important;grid-template-columns:1fr 1fr;gap:8px}
      #instrumente .meter{grid-column:1;grid-row:1}
      #kompassBox{grid-column:2;grid-row:1}
      #swrBox{grid-column:1 / 3;grid-row:2;display:flex!important;flex-direction:row!important;gap:14px;align-items:center;padding:8px 12px!important}
      #swrBox .kopf{flex:1}
      #kompassBox #rotorKlein{max-width:${dt ? 170 : 150}px!important;width:100%}
      #gaugeSvg{max-width:${dt ? 210 : 170}px!important}`;
  }
  if (V === 'C') {
    // links S-Meter ueber der Messzeile, rechts der Kompass ueber beide Hoehen
    css = WERTE + `
      #instrumente{display:grid!important;grid-template-columns:1.25fr 1fr;grid-template-rows:auto auto;gap:8px}
      #instrumente .meter{grid-column:1;grid-row:1}
      #swrBox{grid-column:1;grid-row:2;display:flex!important;flex-direction:row!important;gap:10px;align-items:center;padding:8px 10px!important}
      #swrBox .kopf{flex:1}#swrBox .caps{letter-spacing:.12em}
      #kompassBox{grid-column:2;grid-row:1 / 3;display:flex!important;flex-direction:column}
      #kompassBox #rotorKlein{max-width:${dt ? 180 : 156}px!important;width:100%;margin:auto!important}
      #gaugeSvg{max-width:${dt ? 190 : 160}px!important}`;
  }
  // Rotorfeld im Seitenfluss weg: Kompass antippen oeffnet das Blatt
  css += `#rotorFeld{display:none!important}
    #rotBlatt{position:fixed;inset:0;z-index:12;display:flex;align-items:center;justify-content:center;padding:0 18px;
      background:rgba(4,4,5,.86);-webkit-backdrop-filter:blur(7px);backdrop-filter:blur(7px)}
    #rotBlatt .karte{width:100%;max-width:360px;display:flex;flex-direction:column;gap:12px;padding:16px;
      background:#060608;border:1px solid #2c2c31;border-radius:14px}
    #rotBlatt .rk{display:flex;align-items:center;justify-content:space-between}
    #rotBlatt .gross{width:240px!important;height:240px!important;max-width:none!important;margin:4px auto!important;display:block}
    #rotBlatt .knoepfe{display:flex;gap:8px}#rotBlatt .knoepfe > *{flex:1;margin:0}
    #rotBlatt .rotorRuf{margin:0}
    #rotBlatt .zu{height:40px;border-radius:10px;background:transparent;border:1px solid #2c2c31;color:#7e7e85;
      font:600 var(--f-caption)/1 inherit;letter-spacing:.14em}`;
  st.textContent = css;

  if (BLATT) {
    // Peilung wie im Betrieb: Rufzeichen eintippen, PEILEN
    $('rotorRufFeld').value = 'JA1QRS';
    $('rotorPeilen').click();
    await w(1200);
    const b = mk('<div id="rotBlatt"><div class="karte rotor"><div class="rk"><span class="caps">Rotor</span><span class="chipw" id="rbGrad"></span></div></div></div>');
    const k = b.querySelector('.karte');
    b.querySelector('#rbGrad').textContent = $('rotorGradK').textContent;
    const gross = $('rotorKlein').cloneNode(true); gross.removeAttribute('id'); gross.classList.add('gross');
    k.append(gross);
    const kn = mk('<div class="knoepfe"></div>'); kn.append($('rotorStop'));
    k.append(kn, document.querySelector('.rotorRuf'), $('rotorPeil'));
    k.append(mk('<button class="zu">SCHLIESSEN</button>'));
    document.body.append(b);
  }
  window.dispatchEvent(new Event('resize'));
  await w(1000);
  return V + (BLATT ? ' blatt' : '') + ' peil=' + ($('rotorPeil')?.textContent || '').trim().slice(0, 60);
})()
