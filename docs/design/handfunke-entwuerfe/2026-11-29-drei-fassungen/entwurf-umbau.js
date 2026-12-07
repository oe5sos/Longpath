(async () => {
  const w = (t) => new Promise((r) => setTimeout(r, t));
  const $ = (i) => document.getElementById(i);
  const V = window.__V;
  const st = document.createElement('style'); document.head.appendChild(st);
  const mk = (h) => { const d = document.createElement('div'); d.innerHTML = h.trim(); return d.firstElementChild; };
  const feldVon = (id) => $(id).closest('.feld');
  // Spots mitschreiben (dieselben spot_zeile:-Meldungen, die die Seite fuers Bild nutzt)
  const spots = new Map();
  window.__link.addEventListener('spotzeile', (e) => {
    const a = (e.detail || {}).args || [];
    const hz = parseInt(a[1], 10), ruf = (a[2] || '').trim().toUpperCase();
    if (hz > 0 && ruf) { spots.set(ruf, { hz, ruf, mode: (a[3] || '').toUpperCase(), quelle: (a[4] || '').toUpperCase(), alter: parseInt(a[5], 10) || 0 }); }
  });
  // Grobe Zeiger (Tablet, Handy): Tippflaechen 44 px
  const GROB = `.chip{height:44px}.versatz .chip,.vWert{height:44px}.rotorRuf input,.rotorPeilen{height:44px}`;

  if (V === 'hochA') {
    // Telefon-Reihenfolge, breit gestellt: Bild hoeher, Felder zweispaltig
    st.textContent = GROB + `
      #pan{height:190px}#wf{height:150px}
      header{height:40px}.vfo .hz{font-size:46px}
      #instrumente{gap:10px;margin:10px 12px 0}
      #gaugeSvg,#swrSvg{max-width:130px!important;margin:0 auto}
      #kompassBox #rotorKlein{max-width:96px}
      #tabRaster{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin:10px 12px 0;align-items:start}
      #tabRaster .spalte{display:flex;flex-direction:column;gap:10px;min-width:0}
      #tabRaster .spalte > *{margin:0!important}
      #tabRaster .chip.more{flex:0 0 44px}
      #ft8Feld{margin-top:10px}
      #rotorFeld .rotorreihe{display:flex!important}`;
    const r = mk('<div id="tabRaster"><div class="spalte"></div><div class="spalte"></div></div>');
    $('ft8Feld').after(r);
    const [l, re] = r.children;
    l.append(feldVon('modes'), feldVon('filters'));
    re.append($('feinFeld'), document.querySelector('.sliders'), $('rotorFeld'));
  }

  if (V === 'hochB') {
    // Bild links gross, Bedienleiste rechts (300 px) wie „Combined" am Mac
    st.textContent = GROB + `
      body{display:block}body::after{display:block}
      #tB{display:grid;grid-template-columns:1fr 318px;gap:10px;padding:0 12px;align-items:start}
      #tB .spalte{display:flex;flex-direction:column;gap:10px;min-width:0}
      #tB .spalte > *{margin:0!important}
      #tB .scope{margin:0}
      #pan{height:300px}#wf{height:330px}
      #tB #instrumente{display:flex}
      #gaugeSvg,#swrSvg{max-width:130px!important;margin:0 auto}
      #kompassBox #rotorKlein{max-width:104px}
      #tB .vfo{padding:10px 12px;flex-wrap:wrap;row-gap:2px}
      #tB .vfo .hz{font-size:40px}
      #tB .vfo .spacer{flex-basis:100%;height:0}
      #tB .chips{flex-wrap:wrap}
      #tB .rechts .chip{flex:1 0 calc(33% - 6px)}
      #tB .rechts .versatz .chip{flex:none}
      #tB .versatz .vName{width:50px}#tB .versatz .vNull,#tB .versatz .vPfeil{width:40px}
      #tB .sliders{flex-direction:column}
      #tB .sliders .sl .v{display:inline}
      #ft8Feld .ft8Liste{max-height:none}#pan{height:300px}#wf{height:300px}`;
    const g = mk('<div id="tB"><div class="spalte links"></div><div class="spalte rechts"></div></div>');
    document.querySelector('header').after(g);
    const [l, re] = g.children;
    const vfo = document.querySelector('.vfo'); vfo.classList.add('schicht');
    l.append(document.querySelector('.scope'), $('instrumente'), $('ft8Feld'));
    re.append(vfo, feldVon('modes'), feldVon('filters'), $('feinFeld'), document.querySelector('.sliders'), $('rotorFeld'));
    if (!$('ft8Feld').classList.contains('offen')) { $('ft8Kopf').click(); }
  }

  // ── quer: das Raster aus desktop.js ist schon gebaut (ab 900 px) ──
  const bar = $('dtBar'), links = $('dtLinks'), mitte = $('dtMitte'), rechts = $('dtRechts');
  const QUER = GROB + `#dtBar .chip{height:40px;padding:0 12px}#dtAgcW .chip{height:40px}#dtVersatz .chip,#dtVersatz .vWert{height:40px}`;

  if (V === 'querA') {
    // Zwei Spalten: links Bild + Instrumente + FT8, rechts alles Anfassbare
    st.textContent = QUER + `
      #dtGitter{grid-template-columns:1fr 400px;grid-template-rows:1fr auto;inset:0 0 92px 0}
      #dtBar{display:none}
      #dtMitte{grid-column:1;grid-row:1}
      #dtLinks{grid-column:1;grid-row:2;flex-direction:row;height:210px}
      #dtLinks #instrumente{flex:0 0 470px}
      #dtLinks #ft8Feld{flex:1;max-height:none!important;margin:0}
      .dtLogPnl{display:none}
      #dtRechts{grid-column:2;grid-row:1 / 3;overflow:hidden}
      #dtMitte #pan{height:220px}
      #dtRechts .vfo .hz{font-size:40px}
      .tabPills{display:flex;flex-direction:column;gap:8px}
      .tabPills .chips{flex-wrap:wrap;gap:6px}
      .tabPills .chip{flex:1 0 calc(20% - 6px);height:40px;font-size:12px}
      .tabPills .chip.more{display:none}
      #dtRechts .sliders{flex-direction:row;gap:14px}
      #dtRechts .sliders .sl .v{display:none}
      body.dt .txrow{max-width:none;left:14px;right:14px}`;
    document.querySelector('#dtRechts header .spacer')?.after($('logAuf'));
    const p = mk('<div class="schicht dtPnl tabPills"></div>');
    for (const id of ['bands', 'modes', 'filters', 'schritte', 'dsp']) { p.append($(id)); }
    rechts.insertBefore(p, rechts.querySelector('.sliders'));
    // Filterbreite/Schritt stehen schon in den Pillen
    document.querySelectorAll('#dtRechts .dtZeile:not(.dtAgc)').forEach((z) => { z.style.display = 'none'; });
  }

  if (V === 'querB') {
    // Notebook-Raster verdichtet: Leiste zweizeilig, Log nur ueber den Knopf
    st.textContent = QUER + `
      #dtGitter{grid-template-columns:300px 1fr 340px}
      #dtBar{flex-wrap:wrap;row-gap:8px}
      #dtBar .dtGruppe:nth-child(5){border-left:0;padding-left:0}
      body.dt .txrow{width:300px}
      .dtLogPnl{display:none}
      #dtLinks #instrumente{flex-wrap:wrap}
      #dtLinks #instrumente > *{flex:1 1 40%}
      #dtLinks #ft8Feld{flex:1 1 auto;max-height:none!important}
      #dtRechts .vfo .hz{font-size:40px}
      #dtRechts .mikrow{display:none}
      #dtRechts .dtZeile:not(.dtAgc){display:none}`;
    // „LOG" bleibt im Kopf
    document.querySelector('#dtRechts header .spacer')?.after($('logAuf'));
  }

  if (V === 'querC') {
    // Pult: Bild ueber die ganze Breite, darunter drei Felder
    st.textContent = QUER + `
      #dtGitter{grid-template-columns:1.05fr 1fr 1fr;grid-template-rows:1fr 340px;inset:0 0 92px 0}
      #dtBar{grid-column:2;grid-row:2;flex-direction:column;align-items:stretch;gap:8px;overflow:hidden}
      .dtGruppe + .dtGruppe{border-left:0;padding-left:0}
      #dtBar .dtGruppe .chips{flex-wrap:wrap}
      #dtBar .chip{flex:1 0 auto}
      #dtMitte{grid-column:1 / 4;grid-row:1}
      #dtMitte #pan{height:190px}
      #dtLinks{grid-column:1;grid-row:2}
      .dtLogPnl{display:none}
      #dtLinks #ft8Feld{flex:1;max-height:none!important}
      #dtLinks #instrumente{height:150px}
      #dtLinks #instrumente .ring,#dtLinks #kompassBox svg{max-width:96px!important}
      #dtRechts{grid-column:3;grid-row:2;overflow:hidden}
      #dtRechts .vfo .hz{font-size:38px}
      #dtRechts .dtZeile:not(.dtAgc){display:none}
      #dtRechts .mikrow,#dtRechts #rotorFeld{display:none}
      #dtRechts .sliders{flex-direction:row;gap:14px}
      #dtRechts .sliders .sl .v{display:none}
      body.dt .txrow{max-width:none;left:14px;right:14px}`;
    document.querySelector('#dtRechts header .spacer')?.after($('logAuf'));
  }

  if (V === 'notebook') {
    // Bestehendes Raster, Leerraum genutzt: Log nur so hoch wie seine Zeilen,
    // FT8 und Spots darunter, rechts die Rotorscheibe offen.
    st.textContent = `
      #dtGitter{grid-template-columns:440px 1fr 380px;inset:0 0 34px 0}
      #dtLinks .dtLogPnl{flex:0 0 auto}
      #dtLinks #ft8Feld{flex:1 1 0!important;max-height:none!important}
      .dtSpots{flex:1 1 0;min-height:0;overflow:hidden}
      .spZ{display:grid;grid-template-columns:1fr 96px 46px 52px 44px;gap:6px;height:26px;align-items:center;
        font:11px/1 var(--mono);color:#a6a6ac;padding:0 8px}
      .spZ + .spZ{border-top:1px solid #141417}
      .spZ b{color:var(--text);font-weight:600}.spZ .f{color:var(--orT);text-align:right}
      .spZ .m,.spZ .q{color:#6b6b71;font-size:9px}.spZ .a{text-align:right}
      #dtRechts{overflow:hidden}
      #dtLinks{padding-bottom:62px}
      #rotorFeld .rotorreihe{display:flex!important}
      #rotorFeld .rotorRuf{display:flex!important}
      #rotorFeld .scheibe{width:120px;height:120px}
      body.dt .txrow{max-width:none;left:14px;right:auto;width:440px;bottom:30px}
      #dtMitte .scope{margin-bottom:0}`;
    $('rotorFeld').classList.add('offen');
    window.__link.send('spots:0');
    await w(2500);
    const zeilen = [...spots.values()].sort((a, b) => a.hz - b.hz).slice(0, 12);
    const alt = (s) => (s < 60 ? s + ' s' : Math.round(s / 60) + ' min');
    const pnl = mk('<div class="schicht dtPnl dtSpots"><div class="dtLogKopf"><span class="caps">Spots</span><span class="capsWert">' + spots.size + '</span></div>' +
      zeilen.map((s) => `<div class="spZ"><b>${s.ruf}</b><span class="f">${(s.hz / 1e6).toFixed(4)}</span><span class="m">${s.mode}</span><span class="q">${s.quelle}</span><span class="a">${alt(s.alter)}</span></div>`).join('') + '</div>');
    links.append(pnl);
  }

  window.dispatchEvent(new Event('resize'));
  await w(1200);
  return V + ' ok, spots=' + spots.size;
})()
