# App wie Longpath — Unterschiede und Entwürfe (2026-12-02)

Maßstab: Longpath am Mac (Bildschirmfoto 30.11., `werkzeug/entwuerfe-tx-flaeche-2026-11-30/vorlage.webp`),
`src/gui/StyleConstants.h`, `ContainerWidget.cpp` (Kopfleiste). Alle Bilder sind die **echte Seite gegen
`attrappe.py`**, gerendert in Chrome ohne Fenster (Notebook 1440 × 900, Handy 393 × 852 in dreifacher Auflösung).
Longpath selbst wurde nicht gestartet.

## Sichtbare Unterschiede App ↔ Longpath

| # | Stelle | Longpath | App bisher | Entwurf |
| --- | --- | --- | --- | --- |
| 1 | Panelköpfe | Messingstrich 3 px links vor jedem Titel (`kAmberText` #d8a55f), Kopfleiste im Verlauf `kTitleGrad*`, enge Ecken | kein Strich, Köpfe nur bei Panadapter/Combined abgesetzt, Ecken 10 px | **1** |
| 2 | Schrift auf Knöpfen/Pillen | Systemschrift fett | Monospace normal | **2** |
| 3 | Instrumente | Bezeichnung unten links, Wert groß (22 px, Orange) unten rechts, Skalenzahlen lesbar | Wert klein im Chip oben rechts, Skalenzahlen fast unsichtbar | **3** (nur Notebook) |
| 4 | Frequenz | alle Stellen gleich groß, „MHZ“ versal grau | die letzten drei Stellen kleiner und dunkler | **4** |
| 5 | Abstimmmarke | cyanes Dreieck oben, cyaner Strich | blauer Punkt, grauer Strich | **5** |
| 6 | Fußzeile | MOX • VOX • TUNE groß in Systemschrift, ON AIR versal | klein in Monospace, ohne Trennpunkte | **6** |
| 7 | Kurve am Handy | Messing #c2924f ohne Füllung | blau mit blauer Füllung (bewusste Wahl aus #510, Notebook ist schon Messing) | nicht angefasst — eigene Entscheidung |
| 8 | Kopfzeile | „Longpath“ mittig, Gerät + Temperatur, Uhr, Lautstärke | links: LONGPATH · Longpath · Gerät · Uhr | nicht angefasst |
| 9 | Panadapter-Skala | dB-Skala rechts (+40 … S1), Zeitskala am Wasserfall (0 s / 5 s / 10 s), Bandplan-Leiste | nur S5/S3/S1, keine Zeitskala, kein Bandplan | nicht angefasst (Canvas-Zeichnung, braucht Daten) |
| 10 | Bandbeschriftung | „160m“, „40m“ | „160“, „40“ | nicht angefasst |
| 11 | SWR-Bogen | ohne roten Bereich | Bereich über der Schwelle in gedämpftem Rot (#a86b6d, 42 %) | nicht angefasst — gegen die Regel „kein kräftiges Rot“ prüfen |

## Blätter

| Blatt | |
| --- | --- |
| `0-heute-notebook-1440x900.png`, `0-heute-handy-393x852.png` | Stand vorher |
| `1-panelkoepfe-notebook.png` / `-handy.png` | Messingstrich + Kopfleiste |
| `2-schrift-pillen-notebook.png` / `-handy.png` | Systemschrift fett auf Knöpfen |
| `3-instrumente-wertzeile-notebook.png`, `…-swr-1.42.png` | Wertzeile; zweites Blatt mit einem SWR-Wert (nur der Wert ist eingesetzt, der Zeiger steht still) |
| `4-frequenz-einheitlich-notebook.png` / `-handy.png` | Frequenz einheitlich |
| `5-panadapter-marke-notebook.png` / `-handy.png` | cyanes Dreieck |
| `6-fusszeile-notebook.png` | Fußzeile |
| `7-alle-zusammen-*.png` | 1–6 zusammen: Notebook, Handy 393, Handy 375, Tablet quer |
| `8-gebaut-*.png` | dasselbe mit dem echten `stil.css` auf dem Zweig, ohne eingesetzte Stile |

Geprüft: bei 375, 393 und 430 pt läuft nichts über den Rand (gemessen: keine Breite über dem Fenster).

## Umsetzung

Je Entwurf ein Commit auf `app-design-longpath`, nur `handfunke/stil.css` (Abschnitte am Dateiende,
gleicher Text wie `css/*.css`). Jeder Entwurf lässt sich einzeln zurücknehmen (`git revert`).
Keine Änderung an `app.js`, `tci.js`, `mikrofon.js`, `sendetaste.js`; `SENDEN_FREIGABE` bleibt `false`.
Nicht gepusht, nicht ausgeliefert.

## Runde 2 (Martin: „ziel wäre, fast 1:1 das gleiche wie bei longpath zu haben“)

Die Blätter der ersten Runde sahen im ganzen Fenster alle gleich aus. Dazu kamen
`ausschnitte/*-heute-neu.png` (Ausschnitt, oben heute, unten neu) und
`ausschnitte/vergleich-*.png` (oben Longpath vom 30.11., unten die App).

| Entwurf | Was | Commit |
| --- | --- | --- |
| 9 | jedes Panel mit Kopfleiste im Verlauf, Messingstrich ganz links über die volle Höhe | stil.css |
| 10 | Pillenleiste ohne Kasten, graue erhabene Pillen, Bänder „160m“ (app.js: nur die Beschriftung, nur breit) | stil.css + app.js |
| 11 | Kopfzeile: „Longpath“ mittig in Blau, Gerät und UTC daneben | stil.css |
| 13 | Skalenzahlen an Stehwelle und S-Meter lesbar | stil.css |

Gebaut: `14-gebaut-runde2-*.png` (Notebook, Handy, Tablet quer). Am Handy ändert Runde 2 nichts.

Noch nicht wie Longpath: Combined-Inhalt (Longpath: Mode-Klappliste, LAUTSTÄRKE/RAUSCHMINDERUNG,
MUTE/BIN), Panel-Symbole (Schloss, ⚙, ↗, ×), PK-/LIM-Zeile an den Instrumenten (die App bekommt
keinen Spitzenwert), Bandplan-Leiste und Zeitskala am Wasserfall, Gerätechip in der Fußzeile.

## Runde 3 (Martin: „Ja, Combined“, „das rot im wasserfalls usw. geht auch ab“, „swr und stehwelle sieht auch anders aus“)

| Was | Datei |
| --- | --- |
| Wasserfall überall mit Longpaths Default-Rampe bis Rot; Spanne vom Rauschboden bis zum geglätteten Stärksten (wie die Wasserfall-AGC in `SpectrumWidget.cpp`), mindestens 30 dB | app.js |
| Kurve am Handy und Tablet Messing ohne Füllung wie am Mac (vorher blau gefüllt) | app.js |
| Stehwelle/S-Meter: volle Teilung wie `ReadingSource.cpp` am Notebook, kein Rotbereich ab 2,5 mehr (wie `InstrumentPainter.cpp`), dünne Schwellenmarke | instrument.js, stil.css |
| Combined: Abschnitte LAUTSTÄRKE / FILTER / REGELUNG, AF-Regler im Panel, schwarze Knöpfe mit hellem Rand, Werte in Blau | desktop.js, stil.css |

Bilder: `16-gebaut-runde3-*.png`, `ausschnitte/vergleich-r3-*.png`.

Im Combined fehlt noch, was die App gar nicht bedienen kann: Mode-Klappliste, SNB/APF, L/R,
SQL-Regler, S-ATT, AGC-T-Regler, MUTE/BIN als Text. Das wären neue Bedienelemente samt TCI-Befehlen.

## Runde 4 (Martin: „instrumente sind katastrophal“ — Bild von rv.longpath.at mit Runde 2)

Live lief Runde 2: die andere Sitzung hat `fix/app-ton-neu-aufbauen` bis `a6abe0b3e` übernommen und
ausgeliefert. Dort waren die Skalenzahlen 28 px groß (Entwurf 13) und die linke Spalte 460 px breit.

Jetzt nach `NeedleInstrument.cpp` / `InstrumentPainter.cpp` / `InstrumentFooter.cpp` statt nach Augenmaß:
linke Spalte 290 px (am Mac ~18 %), Bogen knapp halb so breit wie das Panel, Skalenzahlen 9 px
Monospace in Grau (wachsen nicht mit), Fußzeile Versal · „LIM 2.5“ in kAmberDim · Wert 22 px.
Spot-Liste ohne Quellen-Spalte. Vergleich: `ausschnitte/vergleich-r4-instrumente.png`.
Fehlt noch: PK-Wert (Spitzenhaltung) — die App hat keinen.

## Runde 6 (2026-12-03, Martin: „dachte du arbeitest weiter an der app“)

Vorlage: das Bildschirmfoto vom 30.11. (`werkzeug/entwuerfe-tx-flaeche-2026-11-30/vorlage.webp`).

| Was | Nach | Datei |
| --- | --- | --- |
| Spitzenhaltung: Nachlaufstrich am Rand, „PK S8“ bzw. „PK 1.57 · LIM 2.5“ in der Fußzeile, 3 s halten, kein Abklingen | `PeakHold.h`, `InstrumentPainter.cpp` paintPeakNeedle, `InstrumentFooter.cpp` | instrument.js, app.js, index.html, stil.css |
| Zeitstreifen rechts am Wasserfall: 0s, 5s, 10s … (Zeit je Zeile misst die App), ohne LIVE-Knopf, weil die App nicht anhalten kann | `SpectrumWidget::drawTimeScale` | app.js |
| Bandplan-Leiste unten im Panadapter, IARU Region 1, weiße Merkpunkte | `SpectrumWidget::drawBandPlan`, `resources/bandplans/iaru-region1.json` | bandplan.js, app.js |
| SWR mit zwei Nachkommastellen („1.00“) | Vorlage 30.11. | app.js |

Bild: `20-gebaut-runde6-notebook-1440x900.jpg` (gegen die Attrappe, Ton ein).

Nicht gebaut: der Gerätechip der Mac-Fußzeile („FLEX-8400 (Martin) · on · click to switch off“). Den
Gerätenamen zeigt die Kopfzeile schon, und Ausschalten kann die App nicht.

## Runde 7 (2026-12-03, Martin: „arbeite weiter, ich will dir das nicht nach jeder kleinigkeit sagen“)

| Was | Nach | Datei |
| --- | --- | --- |
| „Peak: -43.0 dBm @ 7.1750 MHz“ unten rechts im Panadapter, alle 500 ms, nur bei Spektrum vom Server (dBm) | `SpectrumWidget::setShowPeakValueOverlay` / `drawTextOverlay`, Martins Einstellungen | app.js |
| Combined: Abschnitte RAUSCHMINDERUNG (NR, ANF), NB, SQUELCH mit breiten Knöpfen; sie tippen die Pillen oben an | Vorlage 30.11. | desktop.js, stil.css |
| Mode-Klappliste oben im Combined, wählt über die Mode-Pillen | Vorlage 30.11. | desktop.js, stil.css |
| SWR in der Frequenzzeile: „SWR“, Wert, Balken 120 × 8, grün / ab 2,5 Bernstein mit „!“ | `PanadapterApplet::aktualisiereAnzeigeSwr` | index.html, app.js, stil.css |

Bild: `21-gebaut-runde7-notebook.jpg`.

## Runde 8 (2026-12-03)

| Was | Nach | Datei |
| --- | --- | --- |
| APF neben NB, BIN in der AF-Zeile; nur sichtbar, wenn die Station den Zustand meldet (Longpath ja, Flex-Brücke nein) | `TciProtocol` rx_apf_enable / rx_bin_enable | tci.js, app.js, desktop.js, stil.css, attrappe.py |
| SQL-Schieber neben dem SQL-Knopf, AGC-T-Schieber unter der AGC-Zeile; Grenzen wie das Reglerblatt (Flex 0..100) | Vorlage 30.11. | app.js, desktop.js, stil.css |
| Combined enger, damit die rechte Spalte bei 1200 × 760 nicht hinausragt (vorher +31 px) | Grundregel „alles passt sich der Breite an“ | stil.css |

Bild: `22-gebaut-runde8-notebook-1200x760.jpg`. Weiterhin nicht: SNB und S-ATT (TCI kennt sie nicht), L/R.

## Runde 9 (2026-12-03)

| Was | Nach | Datei |
| --- | --- | --- |
| Spots im Panadapter am Notebook: Rufzeichen fett 16 px, erste Reihe auf halber Höhe, höchstens 3 Reihen, gepunktete Linie nach unten, kein Kasten; Überzählige als „+N“ (je 40 px) | `SpectrumWidget::drawSpotMarkers`, `SpotFontSize` 16, `SpotsStartingHeightPercentage` 50, `SpotsMaxLevel` 3 | app.js |

Am Handy unverändert (dort oben, klein, mit Kasten). Bild: `23-gebaut-runde9-spots-notebook.jpg`.

## Runde 10 (2026-12-03)

| Was | Nach | Datei |
| --- | --- | --- |
| „Ton“ rechts im Panadapter-Kopf, leuchtet solange Ton läuft; TON EIN oben entfällt am Notebook | Vorlage 30.11. (Panadapter-Kopf) | desktop.js, app.js, stil.css |
| Kopfzeile im Combined: „A“, Schloss (tippt LOCK an), Filterbreite; Abschnitt FILTER entfällt (am Mac nicht vorhanden) | `RxApplet` Scheibenknopf, Vorlage 30.11. | desktop.js, stil.css |

Am Handy unverändert. Passt bei 1200 × 760 (612/612). Bild: `24-gebaut-runde10-notebook-1200x760.jpg`.

## Runde 11 (2026-12-03)

| Was | Nach | Datei |
| --- | --- | --- |
| „+N“ im Panadapter antippbar: Liste der versteckten Spots, Antippen stimmt ab | `SpectrumWidget` Spot-Gruppen | app.js, stil.css |
| Zoomleiste S · B · − · + unten links im Wasserfall, 24 × 20, Ecken 6; B = ganzes Band, S = Bandplan-Abschnitt, 10 % Luft, Quelle bandplan.js | `SpectrumOverlayPanel` Zoomknöpfe, `MainWindow.cpp` fitSegments | index.html, app.js, stil.css |
| „2D"/„3D" im Panadapter-Kopf vor „Ton", nennt den Zustand; der 3D-Knopf im Bild entfällt am Notebook | `PanadapterApplet` m_btn3d | desktop.js, stil.css |
| ▲▼ oben rechts: Decke des Panadapters ±10 dB, Boden bleibt, mindestens 10 dB; nach dem ersten Druck hebt ein starker Träger die Decke nicht mehr an; gemerkt im Browser. Feinschritt rückt darunter | `SpectrumWidget` Pfeilreihe des dBm-Streifens (36 × 14) | index.html, app.js, stil.css |
| Sendeleiste am Notebook 290 statt 460 px breit — ragte 160 px in den Wasserfall | Grundregel „nie hinausragen“ | stil.css |

Abweichung: die App kann die Bildmitte nicht verschieben, ohne abzustimmen. B/S wählen deshalb die
kleinste Spanne (6–192 kHz), die den Abschnitt um die jetzige Mitte ganz zeigt. Am Handy unverändert.

## Runde 12 (2026-12-03, Martin: „1" — Flex-Werte über die Brücke)

| Was | Nach | Datei |
| --- | --- | --- |
| Brücke liest RAD:+13.8A (Volts /256) und RAD:PATEMP (degC /64), schickt `pa_sensors:<volt>,<grad>;` einmal je Sekunde | AetherSDR `MeterModel::convertRaw` | flex_tci.py (nur lokal + Server, nie gepusht) |
| Fußzeile: Kachel „TCI" über „On" wie `makeIndicator`, Trennstrich wie `makeSep`, dann „PA 13.8V 31.0°C" wie `SystemTile` | `MainWindow.cpp`, `SystemTile.cpp`, `MetricLabel.cpp` | desktop.js, stil.css, tci.js, attrappe.py |
| Kopfzeile: ganze Grad in Bernstein hinter dem Gerätenamen, bleibt stehen bis 0,75 Grad Abweichung | `DeviceTemperatureStrip.cpp` (Dock) | desktop.js, stil.css |

Abweichung: am Mac steht „FLEX 20°C"; die App zeigt den Gerätenamen schon daneben und hängt nur „20°C" an.
Ohne Meldung der Station bleiben PA-Zeile und Grad unsichtbar. Ob die Flex beide Meter liefert, ist live noch offen.

## Runde 13 (2026-12-03, Martin weg: „mach weiter, nutze die zeit")

Handy und Tablet, die bisher „unverändert" geblieben waren.

| Was | Datei |
| --- | --- |
| Spots am Handy: was in drei Reihen keinen Platz findet, kommt wie am Mac in „+N" (je 40 px), statt Schrift auf Schrift zu legen; Antippen klappt die Liste auf | spots.js (`uebrig`), app.js |
| Skalenzahlen am Handy hell (#c4c4ca) wie am Mac und am Notebook; vorher Zifferblattgrau, kaum lesbar | stil.css |
| Tablet quer: „6m" allein in der letzten Reihe nicht mehr über die volle Breite | stil.css |
| Tablet hochkant: BETRIEBSART samt „…" in einer Reihe (Formel rechnete mit 4 statt 5 Lücken und 38 statt 44 px) | stil.css |
| Tablet hochkant: S-Meter 220 statt 160 px | stil.css |
| Fußzeile am Handy war 474 px breit: Hinweise schrumpfen mit „…", Kopplung und ON AIR bleiben | stil.css |

Bilder: `25-gebaut-runde13-*.jpg` (gegen die Attrappe).

## Runde 14 (2026-12-03 abends)

| Was | Nach | Datei |
| --- | --- | --- |
| „MAG" im Panadapter-Kopf zwischen 2D und Ton; Lupe ±10 kHz um den VFO, eigener Höhenmaßstab (Median −6 dB, Spitze +4 dB, mind. 30 dB), Glättung 0,85/0,15, Kasten auf der vom VFO abgewandten Seite | `PanadapterApplet` m_btnLupe, `SpectrumWidget::fuehreLupeNach` / `paintDurchlassLupe`, `Durchlass.cpp` | desktop.js, app.js |
| Brücke: PATEMP der FLEX-8400 kommt unter src=TX-, nicht RAD | Protokoll der Brücke 03.12. 18:56 | flex_tci.py |

Abweichung: rechts rückt die Lupe unter den Feinschritt-Kasten und wird nie höher als bis zur ersten Spot-Reihe.
Nur am Notebook, gemerkt im Browser (`handfunke.lupe`).

## Runde 15 — LIVE und Zurücklaufen im Wasserfall (03.12., abends)

Nach `SpectrumWidget` (Sub-Epic E aus AetherSDR): Am Notebook merkt sich der
Wasserfall jetzt 6000 Zeilen (an der Flex gut 8 Minuten). Den Zeitstreifen
rechts nach **oben** ziehen läuft zurück; die ganze Streifenhöhe entspricht
der ganzen Historie. Angehalten wird der Streifen 72 px breit und zeigt
UTC-Zeiten („-HH:MM:SSZ“), der **LIVE**-Knopf rechts in der Frequenzskala
leuchtet rot, ein Klick darauf kehrt zurück. Neue Zeilen laufen weiter in
die Historie, das angehaltene Bild bleibt stehen. Ein Griff an den Streifen
verstimmt das Gerät nie.

Abweichungen vom Mac: 6000 Zeilen statt 20 Minuten; der Knopf ist angehalten
40 × 16 statt 40 × 20 (die Skala der App ist 18 px hoch); Handy und Tablet
haben keinen Zeitstreifen und darum auch kein Zurücklaufen.

Dazu: Die Fußzeile meldete in den ersten Sekunden nach dem Verbinden „kein
bild — funkgerät verbunden?“, obwohl der Wasserfall schon lief (ein langsames
Bild wurde auf 0 kB/s gerundet). Behoben in 19240b258.

## Runde 16 — Verbindungsanzeige im Kopf (03.12., abends)

Links in der Kopfzeile wie `ConnectionSegment` (TitleBar.cpp): Zustandspunkt
(verbunden grün pulsierend #6fa384/#33684c, verbindend blau, abgerissen
Messing, getrennt grau), „▲ … Mbps" (was die App hinausschickt: Befehle und
Mikrofon), „— ms", „▼ … Mbps" (alles, was hereinkommt). Hintergrund kAppBg,
Ecke 3 px, Mono halbfett, Raten #6fa384, ms in kTextGroupHead.
Die kB/s rechts oben entfallen am Notebook.

Abweichungen: zwei Nachkommastellen statt einer (die App braucht 0,03 bis
0,2 Mbps; mit einer Stelle stünde immer 0.0 da). Die Laufzeit bleibt „— ms":
TCI kennt kein Ping, und die Brücke beantwortet keine Abfragen. Für eine
echte Zahl müsste die Brücke einen Ping-Befehl bekommen.

Nachtrag Runde 16: Die Laufzeit ist jetzt echt. Die App schickt alle 2 s
`ping:<ms>;`, Brücke und Attrappe antworten sofort mit `pong:<ms>;`. Gezeigt
wird das Mittel der letzten fünf, gefärbt wie `rttColor` am Mac (unter
50 ms grün, unter 150 ms Messing, darüber dunkles Messing). Ohne Antwort seit
6 s steht wieder „— ms" (Longpath selbst kennt den Befehl nicht).

## Runde 17 — Combined: AF-Zeile und L/R wie am Mac (03.12., spät)

- Lautstärke: „AF — 70  MUTE  BIN" wie in der Vorlage. Die Zahl steht ohne %,
  der Lautsprecherknopf der Station ist am Notebook ein Wortknopf „MUTE" im
  Stil von BIN (gedrückt messingfarben). Handy und Tablet behalten Symbol und %.
- L/R: zwischen „L" und „R" steht keine Zahl mehr, wie am Mac.

## Runde 18 — Fußzeile 1:1 wie Longpath (03.12., spät)

Martin: „das design solle wie schon gesagt 1:1 wie bei longpath aussehen,
sofern möglich". Die Fußzeile am Notebook ist jetzt die des Mac, mit den
Werten aus den Quellen:

- links ☰ (#8aa8c0, 16 px), TNF (kAccent, 11 px), die vier Sendeschalter
  wie `TxSwitch` (Punkt 8/11 px, Text 16 px 600, gesperrt 2 px, kTextScale;
  an: MOX/TUNE Messing #c2924f, VOX/PS kAccent), CWX DVK FDX (#3a4a5a), Strich;
- Mitte der Gerätekasten wie `StationBlock` (Netzknopf 28 px mit Ring und ⏻,
  Name Mono 13 fett, darunter „on"/„connecting…"/„off"; Rand Messing #c9a04e,
  wenn verbunden);
- rechts CAT | TCI | PA wie `makeIndicator`/`SystemTile`, dann ✓ PA
  (StatusBadge On), OVERLOAD (AdcOverloadBadge, gedimmt 0,14), MIC (gedimmt),
  ON AIR (StatusBadge Off, beim Senden Tx).

Abweichungen: Der Kasten schaltet das Gerät nicht (TCI kann das nicht);
VOX, PS, TNF, CAT, OVERLOAD und MIC meldet die Station der App nicht, sie
stehen im Ruhezustand da. Die Zustandszeile der App (gekoppelt, Bild, Ton)
bleibt leise zwischen Kasten und CAT, weil sie sagt, warum etwas fehlt.
Unter 1360 px fallen CWX/DVK/FDX und CAT weg (wie die Faltleiste am Mac),
sonst ragte die Leiste bei 1200 px 53 px hinaus. Am Notebook ist die Leiste
38 px hoch (vorher 34), LOCK steht nur noch oben in der Pillenleiste.

## Runde 19 (2026-12-03) — Fensterknöpfe und Größengriff

Vorlage: jeder Panelkopf am Mac trägt rechts 🔒 ⚙ ⤢ ↙ ✕
(`WindowChrome.cpp` WindowTitleBar: 16×16, 11 px, kTextPrimary #dcdce1,
Abstand 6, Schloss 9 px); Panadapter und Combined ohne ⚙. Die linken
Kacheln haben unten rechts den Größengriff (`ResizeGrip::paintEvent`:
Schrägstriche off 4/8, 1 px, kTextPrimary).

- App: dieselben Knöpfe in allen Notebook-Köpfen (STEHWELLE, S-METER, FT8,
  SPOTS, PANADAPTER, COMBINED), Griff in den linken Kacheln.
- Nur Bild: die App hat keine losen Fenster; Titel sagt „in der App ohne Funktion".
- Combined enger gesetzt (Reiter ohne Laufweite, nie umbrechen), damit drei
  Reiter plus Knöpfe bei 1200 und 1440 ohne Überlauf passen (gemessen: 0 px).
- Handy und Tablet unverändert (keine Knöpfe, kein Griff).

## Runde 20 (2026-12-03) — Panadapter mit zwei Kopfzeilen

Vorlage: oben die Fensterleiste „PANADAPTER PAN-0" (🔒 ⤢ ↙ ✕), darunter die
Appletzeile: kurzer Messing-Grip, grüner Punkt, „PANADAPTER · 7.160000 MHZ",
rechts CH 0 (Glaschip 36×14, mono 9 fett #c4c4ca) und TX (60×14, #7a2c2e /
#f0dcdc / Rand #c25a5c), Trennstrich, 2D · MAG · Ton (24 hoch, 12 px, Radius 4),
⚙ und ↙ (`PanadapterApplet.cpp`, `SpectrumStatusOverlay.cpp`).

- App: genau diese zwei Zeilen; 2D/MAG/Ton behalten ihre Funktion, CH 0/TX
  sagen Zustand, ⚙ und ↙ sind nur Bild.
- „TON EIN" bleibt, solange der Ton aus ist (Betreiberwunsch 03.12.).
- Kein Überlauf bei 1200 und 1440; Handy/Tablet unverändert.

## Runde 21 (2026-12-03) — Frequenzskala als eigener Streifen

Vorlage: zwischen Spektrum und Wasserfall ein Trennbalken (kDividerH 4 px,
#304050) und darunter die Skala (kFreqScaleH 28 px, kBadgeInfoBg #161e27),
Zahlen 11 px mittig, ohne Teilstriche, nur ganz oder gar nicht; LIVE sitzt
rechts in der Skala (`waterfallLiveButtonRect`: 32×16 +2 live, 40×20 +4
angehalten). Gemessen in der Vorlage: Grund (20,30,40), Schrift ≈ #a6b0ba.

- App: Skala 18 → 32 px (4 + 28), Farben/Schrift wie oben, LIVE-Knopf und
  sein Klickbereich auf die neue Lage gezogen.

## Runde 22 (2026-12-03) — Schärfe: 1024 statt 373 Punkte

Betreiber: „die gestochen scharfe Grafik in Longpath mit den Farben ist ein
großer Unterschied." Ursache: die App bat um 373 Spektrumpunkte und streckte
sie weich auf ~1500 Gerätepixel; der Wasserfall-Puffer war fest 373 breit
und wurde aus der auf CSS-Breite verdichteten Kurve gefüllt. Mac-Longpath
stellt die Flex auf die Fensterbreite (xpixels).

- Notebook: 1024 Punkte (Grenze der Brücke, `spectrum_start`), Wasserfall-
  Puffer und LIVE-Ring 1024 breit, Zeilen direkt aus den Rohpunkten.
  Umschalten Notebook ↔ Handy/Tablet setzt Puffer neu und bittet den Server
  neu (Handy/Tablet weiter 373).
- Daten: 1 Byte je Punkt, 12 Bilder/s → rund 12 statt 4,5 kB/s.
- Farben: Rampe ist schon Martins Default-Schema; Grundrauschen gemessen
  (0,42,210) gegen (0,44,221) in der Vorlage — passt.

## Runde 23 (2026-12-03) — Kurve, Kopf-Regler, „+", TX-Reiter, ⤢

- **Spektrumlinie** am Notebook durch alle 1024 Rohpunkte statt durch die
  auf CSS-Breite verdichteten (Strich 1 wie `m_lineWidth`).
- **Kopfzeile rechts** wie `MasterOutputWidget`: Lautsprecher, Schieber
  100×16, Glaschip mit der Zahl. In der App ist das die Lautstärke am Gerät
  (AF) — derselbe Wert wie im Combined, beide stellen ihn. Die Glühbirne
  (Fehler-/Wunschformular am Mac) bleibt weg.
- **Oranger „+"** am Ende der Bandleiste (`AddWidgetButton` 19×19, Radius 6,
  kPlus*). Nur Bild — die App hat keine Widgets zum Hinzufügen.
- **Combined-Reiter** wie am Mac: TX · Rotor / Log · Mem · RX. Unter TX
  liegen PWR und MIKROFON PRÜFEN (vorher unter dem Combined). „Speicher"
  heißt jetzt „Mem" (Tooltip „Speicherkanäle"), sonst passt der Kopf nicht.
- **⤢ mit Funktion** (`WindowTitleBar` m_zoomBtn): das Panel füllt die
  Arbeitsfläche, ⤡ stellt zurück; Zeigerinstrumente und Panadapter wachsen
  mit. 🔒 ⚙ ↙ ✕ bleiben Bild.
- Kein Überlauf bei 1200/1440; Handy/Tablet unverändert.

## Runde 24 (2026-12-03) — allein gearbeitet: Trennbalken, Menüs, Panels

- **Trennbalken ziehbar** (`SpectrumWidget` kDividerH, m_spectrumFrac): der
  4-px-Balken über der Frequenzskala teilt Panadapter und Wasserfall,
  20–85 %, gemerkt im Browser. Greifzone Balken ±3 px, Zeiger `row-resize`.
  Treffer jetzt aus clientX/Y statt offsetX/Y (bei skalierter Darstellung
  gemessen 60 statt 329 px daneben) — gilt auch für den LIVE-Knopf.
- **⚙ im Panadapter-Kopf mit Funktion** — Tafel wie das Display-Flyout am Mac
  (`SpectrumOverlayPanel::buildDisplayFlyout`, kPanelStyle, Schieber-Stil):
  Scheme (Default, Enhanced, Spectran, BlackWhite, LinLog, LinRad,
  Clarity Blue — Stufen 1:1 aus `SpectrumWidget.cpp`), WF Gain 0–100,
  Black Lvl 0–125 (Mac-Formeln 0,3 bzw. 0,4 dB je Schritt, bezogen auf
  Longpaths Grundwerte 45/104 → bei Grundwerten unverändert), WF Rate
  1/1 · 1/2 · 1/4, Fill Alpha (Grund 0 = DisplayPanFill False), Grid Lines
  On/Off, Reset. An-Zustand gelb wie `aktivGelb`. Gemerkt im Browser; Esc
  oder Klick daneben schließt. Custom/Muted/… und Cursor Freq, Clarity,
  2D/3D (gibt es schon als Knopf) fehlen bewusst.
- **✕ schließt, „+" holt zurück** (`WindowTitleBar` m_closeBtn,
  `AddWidgetButton`/`WidgetPicker`): S-Meter, Stehwelle, FT8 und Spots
  (linke Spalte) gehen zu, die übrigen wachsen nach; „+" am Ende der
  Bandleiste listet die geschlossenen („Alle Panels sichtbar", wenn keins).
  Gemerkt im Browser. Panadapter und Combined bleiben — ihr ✕ ist weiter Bild.
- **🔓/🔒 mit Funktion** (`WindowTitleBar::setLocked`/`applyLockVisuals`):
  offen 🔓, festgestellt 🔒; dann ist ⤢ blass und ohne Wirkung (ein schon
  großes Panel lässt sich noch zurückstellen) und der Anfasser unten rechts
  blass. ✕ bleibt wie am Mac. Gemerkt je Panel im Browser.
- **⚙ am S-Meter** (`InstrumentApplet::buildContextMenu`): Source zeigt
  „RX: Signal" — TCI meldet nur diesen einen Pegel (`rx_sensors`), Avg/Peak/
  Max Bin stehen blass da statt erfunden. Peak hold Show/Hide, Hold
  1 s/3 s/8 s (`PeakHold` kShortMs/kMediumMs/kLongMs, Grund 3 s), Reset
  (`PeakHold::reset`). Die „PK"-Fußzeile folgt. Gemerkt im Browser.
  Die Klapptafel teilen sich ⚙ Panadapter und ⚙ S-Meter (`klappTafel`).
- **Combined näher an der Vorlage vom 30.11.**: SQL und AGC ohne eigene
  Überschrift; NB/APF als kleine Knöpfe links (wie NB · SNB · APF); die
  AGC-Zeile als Auswahl „Med ▾" · AGC-T · Wert rechts, der Schieber
  darunter über die ganze Breite. Die Auswahl tippt die AGC-Pille an und
  liest ihren Zustand — kein zweiter Weg. BIN stand schon neben MUTE.
  SNB und S-ATT fehlen weiter, TCI kennt sie nicht.
- **Prüfstand `pruefe-notebook.mjs`** (neu): fährt die echte Seite in einem
  kopflosen Chrome (Wegwerf-Profil, offscreen) gegen die Attrappe (`--still`)
  über das DevTools-Protokoll, ohne Zusatzpakete. 40 Prüfungen: Aufbau ohne
  Laufzeitfehler, 1024/373 Punkte beim Umschalten Notebook ↔ Handy und
  zurück, Trennbalken (Grenzen, gemerkt, Zeichenfläche), ⤢/🔒, die vier
  Reiter, ⚙ Panadapter/S-Meter, ✕/„+", Kopfregler 25 %/80 %. Gegenprobe:
  der Abbruch beim Aufbau (`$('agc')` vor dem Einhängen) wird gefangen.
- **Leistung bei 1024 Punkten** (gemessen im Prüfstand, 5 s): 301 Bilder,
  Abstand Median 16,7 ms, 95 % 16,8 ms, Hauptfaden 18–19 % belegt — der
  60-Hz-Takt hält.
- Kopfregler: Ziehen über eine eigene Marke statt `hasPointerCapture`;
  scheiterte das Einfangen, warf es und der Druck verpuffte.

## Runde 25 (2026-12-04)

- ✕ auch am Combined (rechte Spalte), wie am Mac jedes Applet. Nur der
  eigene Kopf schließt — Log und Rotor in seinen Reitern nicht.
- Leere Spalte fällt weg: sind alle Panels einer Seite zu, wächst der
  Panadapter in die Fläche (Rand bleibt 14 px). „+" holt sie zurück.
- Prüfstand `pruefe-notebook.mjs`: +8 Prüfungen (Combined zu, Breite,
  Rand, Neuladen, „+", linke Spalte leer).

## Runde 26 (2026-12-04, Martin: „schön wäre es, wenn man keinen unterschied zwischen longpath und app kennt“)

Vorlage: zwei Bildschirmfotos von Martin, 18:08, Longpath und App nebeneinander an der Flex.

| Was | Nach | Datei |
| --- | --- | --- |
| Kurve gemittelt wie am Mac: Recursive in Leistung, 2,5 s, dazu Light-Glättung (Dreieck in Leistung, 50 Hz je Seite). Vorher 0,6/0,4 in dB (~0,15 s): Rauschen bei S8 statt S4, Kurve zappelte | Martins `DisplaySpectrumAveraging=1`, `…AverageTimeMs=2500`, `…TraceSmoothing=1`; `SpectrumWidget::glaetteFuerBild`, `exp(-dt/tau)` | app.js |
| Wasserfall aus einer eigenen, in dB gemittelten Zeile (LogRecursive, 1 s) | `DisplayWaterfallAveraging=3`, `…AverageTimeMs=1000` | app.js |
| Frequenzsprung, Schieben, Abstimmen: die Mittelung beginnt neu | — | app.js |
| Feinschritt-Kästchen „− 100 Hz +“ am Notebook aus; Longpath hat es nicht, die Schrittweite steht in den Pillen | — | stil.css |

Am Gerät ungeprüft: ob das Rauschen jetzt auf der Höhe des Macs liegt. Ein Rest kann bleiben, weil die Brücke der Flex 1024 Punkte abverlangt, Longpath 4096.

### Runde 26b (2026-12-04, Martins Bild 18:21: Rauschen jetzt S4–S5 wie am Mac)

| Was | Nach | Datei |
| --- | --- | --- |
| Panadapter-Skala am Notebook fest −116,17 … −21,17 dBm wie am Mac; vorher wanderte der Boden mit dem Rauschen. Nur mit dBm vom Server; ▲▼ stellen die Decke wie bisher | `DisplayGridMin`/`DisplayGridMax` | app.js |
| „LIM 2.50“ statt „LIM 2.5“ an der Stehwelle | Bild 18:08 | app.js, index.html |
| „SIGNAL AVER.“ statt „SIGNAL“ am S-Meter, PK dahinter gerückt | Bild 18:08 | stil.css |

Bewusst nicht: „1.00“ an der Stehwelle in Ruhe. Ohne Senden gibt es keinen Messwert; die App bleibt bei „—“.

### Runde 26c (2026-12-04, Martin: „die armaturen (stehwelle und swr) sind auch noch anders“)

Vorlage: Longpath am Mac, Fenster „S-Meter“ 317 × 205, 18:30 (nur angesehen).

| Was | Nach | Datei |
| --- | --- | --- |
| Stehwelle und S-Meter so breit wie das Panel: viewBox mit den Rändern von `NeedleInstrument::paintEvent` (6 px seitlich, Drehpunkt 22/148 Radius über der Unterkante), Bild 100 % breit. Vorher fest 150 px, der Bogen halb so breit wie am Mac | `NeedleInstrument.cpp` | instrument.js, stil.css |
| Skalenzahlen bleiben 9 px, wachsen nicht mit (`paintTicks`); die Schriftgröße in viewBox-Einheiten rechnet ein ResizeObserver | `InstrumentPainter.cpp` | instrument.js, stil.css |
| „SIGNAL AVERAGE“ ausgeschrieben wie am Mac (dort `thetisName()`; „AVER.“ war nur abgeschnitten), PK dahinter | `MeterItem.cpp` | stil.css |

Nur Notebook; Handy und Tablet behalten ihre kleinen Instrumente.

## Runde 27 (2026-12-04, Martin: „bitte schaue nochmals ganz genau, bei allen ecken und enden“)

Longpath am Mac (1448 × 840, 17:35, nur angesehen) Bereich für Bereich gegen die App in derselben Größe;
die Werte aus dem Quelltext, nicht nach Augenmaß.

| Stelle | Longpath (Quelle) | App vorher | Datei |
| --- | --- | --- | --- |
| Pillen | 9 px halbfett #a6a6ac, Verlauf #222227→#141417, Rand #2c2c31 (oben #38383e, unten #1f1f23), Ecken 6, Höhe 19, Abstand 5 (`CommandBar::pillStyle`, `kPill*`) | 10,5 px fett fast weiß, #2e2e33→#222226, Rand #3c3c42, Ecken 5, Höhe 20, Abstand 6 | stil.css |
| Trennstrich der Pillengruppen | 1 px #ffb800 mitten in 14 px (`CommandBar::paintEvent`) | 2 px Bernstein 75 % | stil.css |
| Panelabstand | 2 px zum Fensterrand, 4 px zwischen den Feldern (`kPanelGapPx`, Splitter) | 14 px Rand, 10 px Abstand | stil.css |
| Kopfleiste | 22 px (`kTitleBarHeight`) | 24 px | stil.css |
| Panel-Titel | capsFont 9 px, Laufweite 1,62 px, #828288 (`WindowTitleBar`, `kLabelMid`) | 10 px, 1,2 px, #a6a6ac | stil.css |
| dB-Skala | eigener Streifen 36 px, Grund kPanelBg 220/255, Strich 4 px #909096, Schrift 7 px, S9 Bernstein, bis +60, erst unter der Pfeilreihe (`drawDbmScale`) | Zahlen 9 px rechtsbündig im Bild, „+40“ fehlte (Platz für das alte Feinschritt-Kästchen) | app.js |
| Ton-Knopf | immer „Ton“: an Bernstein, aus graue Pille | aus „TON EIN“ mit pulsierendem Bernsteinrand | desktop.js, stil.css |
| ✕ an einer Spalte | — | schob den Panadapter um die alten 10 px | stil.css, pruefe-notebook.mjs |

Schon gleich und nicht angefasst: CWX/DVK/FDX (#3a4a5a, 11 px fett), Kopfleistenverlauf (kTitleGrad*),
Bänder, Frequenzachse, Zeitstreifen, S/B/−/+.

Bewusst anders: das Menü (File, Radio …) gibt es nur am Mac; die Zustandszeile der App in der Fußzeile bleibt.

## Runde 28 (2026-12-04) — Wasserfall-Farben wie Clarity, alles ziehbar

- Wasserfall (Notebook): Spanne wie Longpath mit Clarity — Boden = 30. Perzentil
  der Wasserfallzeile, je Zeile 0,05 geglättet; Fenster Boden −5 bis +55 dB,
  dann Black Level (125−b)·0,4 und WF Gain g·0,3 abgezogen. Grundwerte der
  Schieber wie Martins Mac: Black 125, Gain 100 (vorher 104/45).
- Größe ziehen: Anfasser unten rechts an jedem Panel (links + Combined) ändert die
  Höhe, links auch die Spaltenbreite; die Spaltengrenzen ziehen wie der Splitter.
  🔒 sperrt, Doppelklick stellt zurück, gemerkt in `handfunke.masse`.
  Bild: 29-gebaut-runde28-gezogen.png (Attrappe, nach dem Ziehen).

## Runde 29 (2026-12-04) — Combined RX wie RxApplet

- RAUSCHMINDERUNG nur noch ANF über die ganze Breite: Am Mac sind die NR-Knöpfe
  in die Leiste oben ausgezogen (RxApplet.cpp, 2026-08-21).
- Antenne als blauer Knopf (#4a7ba8, 11 px fett, ohne Rahmen) in der Kopfzeile
  hinter dem Schloss, wie m_rxAntBtn. Die eigene Zeile „Antenne“ entfällt am Notebook.
- Abschnittsnamen bleiben deutsch: Martins Longpath läuft mit UiLanguage=de
  (longpath_de.ts: VOLUME → LAUTSTÄRKE, NOISE REDUCTION → RAUSCHMINDERUNG).
- Bild: 30-gebaut-runde29-combined-rx.png

## Runde 30 (2026-12-04) — TX-Reiter wie TxApplet

- Band 1: VORLAUF und SWR als Balken (24 hoch, Beschriftung 62, Rinne 8 px, Messing-Verlauf
  #6b5630→#d8a55f, rot #a86b6d ab SWR 2,5; Wert nur beim Senden, sonst „—“), darunter
  Leistung (der echte PWR-Regler), Tune (1 W, die Brücke stimmt immer mit 1 W ab) und Mic.
  Rechts MOX 104×58 und TUNE 104×24.
- Band 2: VOX MON LEV EQ CFC 2-Tone APD ⚙ (20 hoch, Abstand 3, Streckung 2/3).
- Band 3: „PC mic · Default“, rechts „SWR Prot“ (9 px).
- Tune, Mic, MOX, TUNE und die Schalter sind Bild („Wie am Mac — in der App ohne Funktion“):
  Senden ist in der App gesperrt, und die Brücke kennt die Schalter nicht.
- MIKROFON PRÜFEN bleibt darunter (gibt es nur in der App).
- FT8 und Spots bleiben: Longpath hat ein „FT8 DECODER“-Panel mit Dekodierliste und gar kein
  Spots-Panel, es gibt also kein Vorbild.
- Bild: 31-gebaut-runde30-tx-reiter.png

## Runde 31 (2026-12-04) — Leisten wie TitleBar und buildStatusBar

- Wichtigster Fund: Longpaths ThemeFilter färbt beim Start fünf alte Farben in jedem Stylesheet um:
  #3a4a5a → #26262b, #607080 → #7e7e85, #8aa8c0 → #c4c4ca, #203040 → #1f1f23,
  #405060 → #58585e. Die App hatte die alten Werte aus dem Quelltext. Jetzt stehen
  überall die umgefärbten Werte (☰, CWX/DVK/FDX, CAT/TCI, PA-Zeile, Fußtexte, Flyout-Rinnen).
  #00b4d8 bleibt an der Abstimmmarke: Die ist gemalt, nicht per Stylesheet gesetzt.
- Oben: „Longpath“ 16 px fett #4a7ba8; Gerät als Temperatur-Label 11 px #7e7e85, Wert Mono
  11 px #d8a55f; UTC Mono 11 px #a6a6ac rechts, 24 px vor der Lautstärke; Verbindungsanzeige
  Mono 13 px.
- Unten: 46 px hoch, Verlauf #17171b→#0e0e10, Lichtkante oben; „On“ bei CAT/TCI in #6f6.
- Bild: 32-gebaut-runde31-leisten.png

## Runde 32 (2026-12-04) — Rotor / Log, Kopfzeile nur bei RX

- Fehler aus Runde 29 behoben: Die Kopfzeile (A, Schloss, Antenne, Breite) stand auf allen
  Reitern, und auf TX, Rotor / Log und Mem fehlte der Ziehgriff. In Longpath gehört die
  Kopfzeile zum RxApplet, also nur zu RX.
- Letzte Kontakte als Tabelle wie RotorLogbookPanel: UTC · Freq · Call · Band · Mode, Kopf 8 px
  Versal, höchstens 12 Zeilen. Die App kennt keine Frequenz, darum „—“. Kein Unterkopf „Log“ mehr.
- Rose am Notebook mit N E S W (statt O) in #dcdce1 wie RotorDialWidget.
- Offen: Longpaths Rotor / Log hat zusätzlich Rufzeichenfeld, QRZ, Stationskarte,
  SHORT/LONG/DIST/LOC, Rotorband, Rotate/LP/Stop und SENT/RCVD. Das ist eigene Arbeit.
  „Mem“ gibt es in Longpath nicht, der Reiter ist eine Eigenheit der App.
- Bild: 33-gebaut-runde32-rotor-log.png

## Runde 33 (2026-12-04) — Rotor-Bedienung im Reiter Rotor / Log

- Wie RotorLogbookPanel: oben die Rufzeichenzeile (Feld 16 px fett + PEILEN), unter der Rose
  DREHEN (dehnt sich) und STOP (schmal), darunter die Peilung mit KURZ/LANG. Es sind die
  vorhandenen Elemente samt Hörern. Sichtbar nur, solange die Station einen Rotor meldet.
- Geprüft gegen die Attrappe: JN78 → KURZ 53°, LANG 233°, Knopf „AUF 233° DREHEN“.
- Bild: 34-gebaut-runde33-rotor-bedienung.png

## Runde 34 (2026-12-04) — Rotor / Log vollständig wie RotorLogbookPanel

- Form „Schmal“ wie bei Martin (Combined 333 × 653): Rufzeichenzeile (Feld 16 px fett, QRZ,
  LOG in Gelb, ⚙), Stationskarte (Land/Locator · km, darunter „schon gearbeitet“),
  SHORT/LONG/DIST/LOC, Rose ohne Kasten, Rotorband 300×34 (Nadel #d8a55f, Ziel #4a7ba8),
  Rotate/LP/Stop, SENT/RCVD (46 px), „Log QSO“ (volle Breite, #d8a55f/#6b5426),
  Statuszeile, Tabelle der letzten Kontakte.
- Es wandern die vorhandenen Elemente: Rufzeichen, RST, Meldung und Dupe-Zeile aus dem
  QSO-Blatt. Gepeilt wird wie im Rotorfeld (rotor_peilung:), eingetragen wie im QSO-Blatt (log_qso:).
- Peilen nach 0,7 s Tipp-Pause oder mit Enter. Enter trägt am Notebook NICHT ein, dafür gibt es
  LOG und „Log QSO“. Am Telefon bleibt Enter = Eintragen.
- QRZ öffnet qrz.com im neuen Reiter, wie überall in der App. Den Abruf ins Panel (Foto, Name)
  macht nur Longpath selbst.
- Rotorband und Rotate/LP/Stop erscheinen nur, wenn die Station einen Rotor meldet.
- Kein Kommentarfeld: log_qso: kennt keinen Kommentar.
- Prüfstand pruefe-notebook: 7 neue Prüfungen (Kopfzeile, Gitter, Enter, Log QSO, Tabelle).
- Bild: 35-gebaut-runde34-rotor-log-voll.png

## Runde 35 (2026-12-04) — Ränder: niedrige Fenster, Combined bis unten

- Die Knopfleiste links im Panadapter (+RX, +TNF, BAND …, `SpectrumOverlayPanel`) hat
  Martin abgeschaltet (`ChromeSpectrumButtons` = false in allen Profilen), darum fehlt sie in
  der App mit Absicht. Ebenso gibt es kein S-Meter im Pan-Kopf (`panReadouts smeter:false`).
- Combined füllt die rechte Spalte bis zur Unterkante des Panadapters, so wie Kombi bei Martin
  (333 × 669 neben dem 653 hohen Pan). Eine von Hand gezogene Höhe gilt weiter.
- Die gesperrte Zeile „SENDEN · NUR IN DER APP“ vom Telefon lag am Notebook halb unter der
  Fußleiste. Am Notebook ist sie weg; gesendet wird dort über MOX.
- 1200 × 750: Stehwelle und S-Meter drückten FT8 und Spots auf 0 px. Die Bögen werden jetzt mit
  der Fensterhöhe kleiner, bei 900 px Höhe bleibt alles gleich (153 px).
- Die Kopfzeile des Panadapters bricht nicht mehr zweizeilig um, sondern kürzt mit „…“.
- Bild: 36-gebaut-runde35-1200x750.png

## Runde 36 (2026-12-04) — FT8-Liste wie Ft8Applet

- Longpath zeigt die Funde als dicktengleiche Liste in einer schwarzen Mulde (`m_list`:
  kInsetBg #050507, Rand kInsetBorder #232329, Mono 11 px kTextPrimary), darüber den
  Spaltenkopf in kTextInactive (`Ft8Applet::spaltenkopf`: UTC dB DT Freq Message).
- Die App zeigt am Notebook jetzt dieselbe Form: UTC · Freq · Call · Mode. TCI liefert je Fund
  nur Ruf, Hz, Mode und Alter (`spot_zeile`, TciServer.cpp), darum fehlen dB und DT, und statt
  der Nachricht steht das Rufzeichen („Call“, nicht „Message“). Erfundene Spalten gibt es nicht.
- UTC ist der Anfang der 15-s-Runde, aus dem Alter zurückgerechnet; Freq ist der Tonabstand
  in Hz wie in WSJT-X.
- Gewählte Zeile in Gelb (aktivGelb), Peilzeile mit kleinen Knöpfen im buttonBaseStyle.
  Telefon und Tablet bleiben wie bisher.
- Bild: 37-gebaut-runde36-ft8.png

## Runde 37 (2026-12-04) — Spots wie „Spot List“ im SpotHub

- Vorbild `SpotHubDialog` Reiter „Spot List“ (`SpotTableModel`): Time HH:mm · Freq (kHz) mit einer
  Stelle, rechtsbündig · DX Call · Mode · Source, Tabellenstil `Style::tableStyle()` (Mulde,
  Kopf 8 px Versal kTextScale, Zebra kGlassPanelBot #0e0e10, Zeile 20 px).
- Die Zeit ist aus dem Alter zurückgerechnet; Comment, Spotter, Entity usw. liefert `spot_zeile`
  nicht, darum fehlen diese Spalten. Klick auf eine Zeile stimmt ab wie bisher.
- Telefon und Tablet unverändert.
- Bild: 38-gebaut-runde37-spots.png

## Runde 38 (2026-12-04) — Mem wie MemoryDialog

- Tabelle wie `MemoryDialog` (kInsetBg-Grund, Zebra #1a1a1e, Gitter #1f1f23, 11 px, Kopf auf
  #1a1a1e in kTextSecondary, 22 px Zeilen). Spalten in der Reihenfolge von `MemoryList`:
  # · RX Freq (6 Stellen) · Name · DSP Mode. Statt „Group“ steht die Speichernummer; mehr meldet
  TCI nicht. Klick ruft den Speicher ab wie bisher.
- Offen bleibt Martins Frage, ob der Reiter überhaupt bleiben soll (bei ihm hat Kombi nur
  Tx · RotorLog · Rx).
- Bild: 39-gebaut-runde38-mem.png

## Runden 39–49 (2026-12-04, Abend) — Pan, Spots, FT8, Tasten

- **39 Wasserfall-Schemata:** Muted, Slate blue, Night, FT8 amber, Teal green mit den Stufen 1:1
  aus `SpectrumWidget.cpp`, Reihenfolge wie das Display-Flyout. Custom fehlt, weil es an
  Einstellungen hängt. WF Rate bleibt als Eigenheit der App.
- **40 S-Streifen nach den Spots:** `drawDbmScale` läuft nach `drawSpotMarkers`. Ein Rufzeichen am
  rechten Rand verschwindet unter dem Streifen, statt hineinzuragen. Bandplan, Peak, Skala und
  LIVE folgen danach.
- **41 Tastenkürzel** aus `HotKeyActionList.cpp` und `MainWindowHotKeyTargets.cpp`:
  - Shift+←/→ geht zehn Schritte, [ ] ändert den Schritt, L sperrt (Lock).
  - B/V wechseln den Filter, ↑/↓ und Num+/− ändern AF um 5, U und Num* schalten Mute.
  - J/H wechseln das Band, X/Z den Mode, =/− zoomen.
  - R schaltet NR, E NB, A ANF, I RIT, O XIT.
  - Senden-Kürzel bleiben ohne Wirkung.
- **42 Spot-Klicks im Panadapter:**
  - Ein Linksklick auf ein Rufzeichen stimmt ab (bisher QRZ; am Telefon bleibt QRZ).
  - Der Rechtsklick bietet Tune to / Turn rotor to… / Copy Callsign / Lookup on QRZ.
  - Remove Spot fehlt, weil `spot_delete` nur ein Platzhalter ist.
  - Die rechte Maustaste stimmt nicht mehr ab.
- **43 Rechtsklick in der Spot List** wie `SpotHubDialog`: Tune to / Turn rotor to… /
  Take Spot. „Turn rotor“ wählt das Ziel nur vor; gedreht wird mit dem Drehknopf der App.
- **44 Zoomleiste** S·B·−·+ 36 px über dem Boden des Wasserfalls wie
  `repositionZoomButtons`.
- **45 Durchlass und VFO-Marke** wie `drawVfoMarker` bei Martins Einstellungen:
  - Im Spektrum die Filterfarbe bis an den Bandplan.
  - Im Wasserfall eine helle Tünche (#dce6f0 α60).
  - Kanten in Türkis bzw. Hell, Mittellinie 2 px (1 px, wenn eine Kante näher als 4 px liegt).
  - Dreieck 12 × 10. Bild 40.
- **46 Spot List** am Notebook: neueste oben (Sortierung Spalte 0, absteigend).
- **47 FT8-Liste** am Notebook: neueste unten, die Liste bleibt am Ende stehen wie
  `zeichneListe`.
- **48 Hinweise wie StatusToast** bei [ ] („Tune step …“) und L („Slice A locked.“). Bild 42.
- **49 Doppelklick auf ein Rufzeichen:** stimmt ab und übernimmt das Rufzeichen in Rotor / Log
  (`takeSpot`). Bild 41 zeigt das Menü aus Runde 42.
- **Absichtlich nicht übernommen:**
  - Cursor Freq: Martin hat es aus.
  - FT8-Doppelklick: der ruft an, das ist Senden.
  - Hover-Feinheiten an Combined-Knöpfen.

## Runden 50–53 (2026-12-04, später Abend) — Tooltip, Spalte, Teilung, Zeiger

- **50 Tooltip über Spots** wie `spotTooltip`: Rufzeichen, Mode, Source, Spotted (UTC); bei „+N“
  die Liste. Das Spot-Menü hat jetzt den Grund #1a1a1e.
- **51 ☰ unten links** blendet die rechte Spalte ein und aus (wie die Menüleiste am Mac).
- **52 Skala und Gitter** nach `frequenzSchritt` / `freqScaleLabel`: Teilung über die Breite links
  vom S-Streifen, Stellen je nach Schritt. Gitter alle 10 dB, senkrecht auf den Skalenmarken,
  dazwischen gepunktete Fünftel, Haarlinien wie bei Martin (DisplayGridHairline).
- **53 Zeiger:** Fadenkreuz in Pan und Wasserfall, Hand über einer Spotmarke.
- **Geht nicht über TCI:** Ziehen an der Frequenzskala verschiebt am Mac die Ansicht
  (`m_draggingPan`). TCI meldet die Bildmitte (`dds:`), kann sie aber nicht setzen. Dafür bräuchte
  Longpath einen neuen Befehl.

## Runden 54–60 (2026-12-04, Nacht) — Achse, Bildmitte, Rad, Zeiger, Frequenzzeile

- **54 Frequenzachse W−36** wie `specRect`/`wfRect` (`w - effectiveStripW()`, immer 36): Kurve,
  Gitter, Skala, Bandplan, Spots, Lupe, Peak, Wasserfall (auch angehalten), Durchlass, Strich,
  Wischen und Klick rechnen über `achseBreite()`. Im Streifen wird nicht abgestimmt. Telefon
  unverändert.
- **55 Bildmitte `dds:`** für Spots, FT8-Marke, Klick und den Strich beim Wischen (bisher die
  VFO). Bei Longpath dasselbe, an der Flex nicht: dort standen die Rufzeichen neben ihrer Frequenz
  auf der Skala, und ein Klick landete daneben.
- **56 Rad** über dem dBm-Streifen: 5 dB Bereich je Raste (10–200). Shift+Rad verschiebt den
  Bereich um 5 dB (`m_refLevel`); am Mac kommt das als deltaX.
- **57 Raster** beim Klick und beim Ziehen = Abstimmschritt (`m_stepHz`), am Telefon weiter nach
  der Spanne.
- **58 dBm-Streifen ziehen** verschiebt den Bereich (`m_draggingDbm`), Zeiger ↕. Boden und Decke
  folgen sofort statt nachzugleiten.
- **59 Zeiger ↔** über dem Durchlass in Pan und Wasserfall (`SizeHorCursor`).
- **60 Frequenzzeile** wie `panReadoutRow`: 34 px, 22 px in kAmberText, MHZ 9 px in kAmberDim,
  unten kBorder (bisher 41,5 px und 28 px).
- **Geprüft, passt schon:** deutsche Titel (Martin hat UiLanguage=de: STEHWELLE, LAUTSTÄRKE,
  RAUSCHMINDERUNG). Spot-Menü, Tooltip und Hinweise stehen nicht in `longpath_de.ts`, also auch am
  Mac englisch. Rechtsklick ins leere Spektrum (Add slice / Float / Calibrate / KiwiSDR) geht
  über TCI nicht.

## Runden 61–64 (2026-12-04, Nacht) — Kurve, Spot List, Hover, Log

- **61 Kurve wie bei Martin:** DisplayTraceHalo/SoftEdge an, also ein Hof in Kurvenfarbe (0,22 → 0
  über 3 px je Seite), Kurve mit Deckkraft 0,9 (kTraceAlpha). Dazu Peak Hold (DisplayPeakHoldEnabled,
  Reset 1000 ms): 0,75 px, Deckkraft 0,55. Neu bei jedem neuen Ausschnitt.
- **62 Spot List:** Ein Klick wählt die Zeile (Mulde), erst der Doppelklick stimmt ab, wie
  `SpotHubDialog`. Keine Hover-Fläche mehr.
- **63 Hover in beide Richtungen:**
  - Ein Rufzeichen im Bild wählt seine Zeile in der Spot List.
  - Eine Zeile unter der Maus bekommt im Bild einen gelben Rahmen (2 px, #ffff00/220).
  - Aus der Prüfung von 54–61: Der Strich beim Wischen steht auf der gerasteten Frequenz.
- **64 Log-Tabelle** im Rotor/Log wählbar (Mulde), wie `m_recent`.
- **Gefunden, nicht geändert:** Die Mem-Tabelle am Mac (`MemoryDialog`) wählt mit kAccent #4a7ba8,
  also blau. Die App macht es gleich; das widerspricht aber der Regel „kein Auswahl-Blau“. Frage an
  Martin zusammen mit der Mem-Frage. Gradient, TX-Filter und die Overlay-Schlüssel S-Meter/Kompass
  wirken bei Martin nicht oder nur beim Senden.

## Runde 65 (2026-12-04, Nacht) — Spot-Farben wie am Mac

- Am Mac färbt `drawSpotMarkers` jeden Spot einzeln: Override (bei Martin aus) → DXCC
  (`DxccSpotColours.h`: neues Land kBusyAmber #d4a23c, neues Band/Betriebsart kAmberWarn #a8853f,
  schon gearbeitet = Farbe der Quelle) → Farbe der Quelle (POTA/SOTA/FreeDV) → Cyan #00b4d8.
  Cluster und RBN haben keine eigene Farbe, sind am Mac also meist **Cyan**. Die App malte alles in
  Messing.
- Die App kennt weder Log noch cty.dat, darum rechnet jetzt **Longpath** die Farbe:
  `spot_zeile` hat ein siebtes Feld `#rrggbb` (TciServer.cpp, gleiche Reihenfolge wie
  drawSpotMarkers). Die App nimmt es; ohne Feld (älteres Longpath) bleibt Messing.
- Dahinter die Pille wie am Mac: `IsSpotsOverrideBackgroundColorsEnabled` (Vorgabe True),
  #0a0a14 mit 48 %. Runde 9 hatte „kein Kasten“ notiert, das stimmte nicht.
- Am Notebook verblasst ein Spot nicht mehr nach Alter (am Mac gibt es das nicht); am Handy bleibt es.
- **Braucht ein neues Longpath**, damit die Farben ankommen. C++ nur per Syntaxprüfung
  geprüft (Platte zu voll für einen Bau), `tst_tci_spots` erwartet jetzt sieben Felder und Cyan.
- Bild: `66-gebaut-runde65-spotfarben.png`

## Runde 66 — Spot List: Spaltenfarben

- `SpotTableModel` ForegroundRole: DX Call #00b4d8, Freq #e0d060; in der App fehlten beide.
  Die gewählte Zeile bleibt hell (#f0f0f4).

## Runde 67 (2026-12-05) — Log-Tabelle mit Frequenz und Submode

- Am Mac zeigt `RotorLogbookPanel` m_recent FREQ mit drei Stellen (unbekannt: Strich) und als
  Mode den Submode, wenn es einen gibt (FT4 statt MFSK). Die App zeigte in FREQ immer „—“,
  weil `log_qso_zeile` keine Frequenz trug.
- `log_qso_zeile` hat jetzt die Felder 9 (Freq MHz, leer = unbekannt) und 10 (Submode),
  TciServer.cpp. Im Dock als `3db15b8df`, `tst_tci_logbuch_lesen` grün, Gegenprobe mit alter
  Fassung rot. Ohne neues Longpath bleibt FREQ ein Strich.
- Bild: `67-gebaut-runde67-logfreq.png` (Attrappe)

## Runde 68 (2026-12-05) — FT8-Liste mit dB und Nachricht wie Ft8Applet

- Am Mac zeigt `Ft8Applet::zeilentext` je Fund `UTC dB DT Freq  Message` und färbt wie
  `haengeAn`: CQ in kAmberText, ein neues Land fett in der DXCC-Farbe, „an mich“ grün fett.
  Die App zeigte nur UTC · Freq · Call, weil `spot_zeile` weder dB noch Nachricht trug.
- `spot_zeile` hat jetzt Feld 8 (dB, leer = nicht gemessen) und Feld 9 (Kommentar; bei eigenen
  Funden „FT8 <Nachricht>“). Im Dock `034e5e604`, `tst_tci_spots` grün, Gegenprobe rot.
- Die App zeigt am Notebook damit UTC · dB · Freq · Message mit den Farben für CQ und neues
  Land. **DT fehlt** — der Spot trägt es nicht; die Spalte fällt weg statt leer zu stehen.
  **„An mich“ (grün)** fehlt, weil die App das eigene Rufzeichen nicht kennt. Ohne neues
  Longpath bleibt die Form von Runde 36.
- Bild: `68-gebaut-runde68-ft8-nachricht.png` (Attrappe)

## Runde 69 — Spot-Tooltip mit Spotter und Kommentar

- `spotTooltip` am Mac: Rufzeichen, Mode, Source, Spotter, Kommentar, Spotted. `spot_zeile`
  Feld 10 = Spotter (Dock `d87525176`); die App zeigt Spotter und Kommentar, wenn sie kommen.

## Runde 70 — FT8 „an mich“ grün und fett

- `spot_zeile` Feld 11 = an mich (0|1). Longpath entscheidet mit dem eigenen Rufzeichen
  (`AppSettings::stationCallsign`), dieselbe Regel wie Ft8Applet (Wort, auch in `<…>`, kein
  Teilwort); die App muss das Rufzeichen nicht kennen. Dock `a18b43c5b`, Gegenprobe ohne
  Klammer-Regel rot. Die App färbt in der Reihenfolge von `zeilenart`: an mich (kGreenText
  #6fa384, fett) vor neuem Land vor CQ.
- Bild: `70-gebaut-runde70-ft8-an-mich.png`

## Runde 71 — Antenne RX/TX wie im RxApplet

Umschalten RX und TX ging schon (antenna_rx/antenna_tx, gegen die Attrappe geprüft).
Am Notebook stand aber eine einzige blaue Pille „ANT2ANT1“, bei gleichen Antennen nur
„ANT1“. Jetzt wie m_rxAntBtn/m_txAntBtn: zwei flache Knöpfe, RX #4a7ba8, TX #c25a5c,
immer beide; jeder öffnet nur seine Liste, links unter dem Knopf, und eine Wahl schließt sie.
Bild: 71-antenne-rx-tx.png

## Runde 72 — Kommentar beim Eintragen wie „comment“ im RotorLogbookPanel

Am Mac steht rechts neben SENT/RCVD ein Feld „comment“ (m_comment, Streckung 1), es landet als
ADIF COMMENT im Logbuch und wird nach dem Eintragen geleert. In der App fehlte es.
- Longpath: `log_qso:<ruf>,<rst s>,<rst r>[,<kommentar>]` — alles nach dem dritten Komma ist EIN Text
  (Kommas bleiben), höchstens 200 Zeichen. Älteres Longpath lässt ihn weg. Dock mit Prüfstand
  (tst_tci_qso_eintragen: derKommentarKommtMit, ohneKommentarKeinFeld), Gegenprobe rot.
- App: Feld am Notebook in der SENT/RCVD-Zeile, am Telefon unter den RST-Feldern; `;` und
  Steuerzeichen werden zu Leerzeichen; nach „eingetragen“ leer.
Bild: 72-log-kommentar.png

## Runde 73 — iPad quer: nichts ragt mehr hinaus

Breitenprüfung (Grundregel „alles passt sich der Breite an“) über 768–1920 Punkte: bei iPad quer
(1024 × 768, `tabQuer`) war die Seite 1085 breit — die linke Spalte `1fr` nahm die Mindestbreite
des Panadapters an, die rechte Spalte lag 61 Punkte außerhalb. Jetzt `minmax(0,1fr)`. Danach
wurde unten die FT8-Liste zu schmal („+2330 H“) und SWR/PWR/ALC ragte 11 Punkte aus dem Kasten:
Instrumente geben bis 300 nach, FT8 hält 260, beide rücken per Container-Abfrage zusammen.
Geprüft 768×1024, 820×1180, 1024×768, 1180×820, 1280×800, 1366×1024, 1440×900, 390×844, 844×390:
Seitenbreite = Fensterbreite, kein Kind ragt aus seinem Kasten.
Bild: 73-ipad-quer.png

## Runde 75 — FT8: DT-Spalte wie im Ft8Applet

Am Mac zeigt `Ft8Applet::zeilentext` „UTC dB DT Freq Message“; der App fehlte DT, weil der
Zeitversatz zwischen Dekoder und Spotliste verloren ging. Longpath reicht ihn jetzt durch
(DxSpot → RadioModel → SpotData → `spot_zeile` Feld 12, eine Nachkommastelle, leer ohne
Messung; Dock 7a9dcc441, Gegenprobe fällt). Die App zeigt die Spalte nur, wenn Longpath sie
schickt — ein älteres Longpath behält die Zeile von Runde 68.
Bild: 75-ft8-dt.png

## Runde 76 — „worked“-Zeile wie m_workedLine

Unter dem Rufzeichen steht im Notebook jetzt der Wortlaut von
`RotorLogbookPanel::updateWorkedLine`: „not in your log“, „worked once, last 2026-10-02“,
„worked 3×, last …“, in kTextSecondary, 11 px. Am Telefon bleibt der deutsche Satz mit DUPE.
Nicht übernommen: „NEW DXCC“ und „new band for <Land>“ — die rechnet der Mac aus WorkedBefore
je Land, und `log_dup_ok:` liefert sie nicht.
Bild: 76-worked.png

## Runde 77 — Stationszeile und DIST wie am Mac

Stationszeile im Rotor/Log wie `onCallsignEdited`: „Japan · 9152 km (from prefix)“; ein
unbekanntes Prefix lässt sie leer (vorher „… keine Peilung — unbekanntes prefix“). Kilometer wie
`m_roWeite` ohne Tausenderpunkt. Ein getippter Locator bleibt „Locator JN78 · 111 km“.

## Runde 78 — „Flex am Mac in Benutzung“ statt „Keine Antwort“ (05.12.)

Live gesehen: Longpath am Mac hat die Flex, die Brücke weist die App mit
`tx_err:Flex ist am Mac in Benutzung` ab, das Blatt sagte aber „Keine
Antwort“ bzw. „verlangt ein Token“. Jetzt steht dort der Grund. Attrappe
`--belegt` spielt die Abweisung nach; Gegenprobe mit der alten Fassung
zeigt den Token-Satz.

## Runde 79 — PK-Zeile wird nie überdeckt (05.12.)

Live in Martins Safari: im 200 px schmalen S-Meter lag das große „S4“ auf
„PK S5“. Am Mac ist die Fußzeile ein QHBoxLayout (Beschriftung, 14 px, PK
mit Dehnung, Wert mit wachsender Mindestbreite): PK wird abgeschnitten,
nie überdeckt. Die App setzt jetzt das rechte Ende von PK 14 px vor den
Wert (gemerkte größte Breite) und schneidet ab. Gegenprobe bei 200 px:
alt PK 137–170 px über dem Wert ab 161 px, neu endet PK vor dem Wert.

## Runde 80 — ⚙ im Panadapter ist ein Menü wie am Mac (05.12.)

Martin: „dieses geöffnete Fenster schaut nicht nach Longpath aus.“ Am Mac
öffnet ⚙ kein Regler-Fenster, sondern das QMenu aus
`PanadapterApplet::buildDisplayMenu`. Die App zeigt jetzt dieselben
Einträge in derselben Reihenfolge, im App-Stil von Longpath (AppTheme.h:
#1a1a1e, Schrift #dcdce1, Rand #2c2c31, Auswahl #2d5885). Häkchen und
Untermenüs erscheinen wie in Qt. Was über TCI nicht geht, steht grau da.
Es funktionieren Passband magnifier (= MAG), Waterfall scheme (die
sechs Schemata des Macs) und Waterfall speed (Normal/Slow/Very slow =
jede 1./2./4. Zeile, die ms sind gemessen). Die alten Regler liegen
unter „All display settings…“. In der Gegenprobe mit der alten Fassung
fällt der Prüfstand um.

## Runde 81 — BANDWIDTH FILTER wie am Mac (05.12.)

Martin: „weiters sollte auch die Bandwidth gezeigt werden“, dazu ein Foto
seines Macs. Das Panel steht wie in seinem Profil LOGBUCH oben in der
Mitte über dem Panadapter, 205 px hoch. Gebaut nach
`BandwidthFilterApplet` und `BandwidthFilterPane`:
- Versenkte Fläche mit Durchlass-Streifen, Bernstein-Kurve (Verlauf,
  Hof, im Durchlass gefüllt) und blasser Mittelwertlinie.
- Pegelraster mit dBm, Kanten und Griffe, LOW/HIGH CUT mit Zahl und
  Breitenchip, Kapsel „RX1 · USB“, Achse auf runden Frequenzen.
- Darunter LOW / WIDTH / HIGH (eintippbar; WIDTH hält bei SSB die nahe
  Kante), MEMORY VAR 1 · VAR 2 · ↺ Centre, SPAN AUTO → 4/10/20/40 kHz.
- Griffe und Durchlass lassen sich in 10-Hz-Schritten ziehen; VAR 1
  füllt sich dabei selbst, Rechtsklick legt ab.
- Bei LSB wird gespiegelt wie bei den Filterpillen.
- ✕ und „+“ wie bei den anderen Panels. Bei schmaler Breite fallen
  zuerst die Wortmarken, dann Memory.

Der Prüfstand fährt alle Bedienpunkte. In der Gegenprobe mit der alten
Fassung fehlt das Panel, und der Prüfstand fällt um.

## Runde 82 — Anzeigezeile und S-Skala im ⚙ schaltbar (05.12.)

Drei Einträge im ⚙-Menü sind jetzt nicht mehr grau, weil die App sie kann:
- **Frequency readout, SWR readout, S-meter readout** schalten die
  Frequenzzeile wie `PanadapterApplet::setFrequencyReadoutShown` usw.
  Der S-meter readout ist neu (`m_anzeigeSMeter`): „S“, Wert wie
  `sigFormat`, Balken 120 × 8 nach `signalFraction` (S9 bei 0,66) und
  dBm. Grundstand wie Martins Profil (panReadouts): Frequenz und SWR an,
  S aus.
- **S-units on the scale** schaltet den rechten Streifen auf dBm-Marken
  um, wie `drawDbmScale`: Schritt 20/10/5/2 dB nach `adaptiveStepDb`.
  Grund ist an, wie Martins `DisplaySUnitsScale`.

Die Gegenprobe mit der alten Fassung fällt um.

## Runde 83 — Trace smoothing und Trace speed im ⚙ (05.12.)

Beide Untermenüs sind jetzt wählbar, mit den Werten des Macs:
- **Trace smoothing**: Off/Light/Medium/Strong/Very strong =
  `glaetteFuerBild` mit 0/50/100/200/400 Hz je Seite und mindestens
  0/1/2/4/8 Punkten (Dreieck in Leistung).
- **Trace speed**: 50/150/350/1000/2500 ms. Wie `spurZeitSek` teilen
  Medium, Strong und Very strong die Zeit durch 2, 4 und 8.
- Ein fremder Wert erscheint als „Custom (N ms)“, gesperrt.

Grund wie Martins Mac: Light, 2500 ms. Das Bild bleibt also so, wie es
war. Die Gegenprobe mit der alten Fassung fällt um.

## Runde 84 — Spectrum scheme und ein Fehler aus Runde 82 (05.12.)

- **Spectrum scheme** im ⚙ ist wählbar, nach `Farbschema::durchlassFuer`:
  FT8 amber, Brass (muted), Teal green, Slate blue und Night mit Fläche
  (Alpha oben/unten) und Kante (Alpha 190). Standard bleibt Martins
  Filterfarbe. Das BANDWIDTH FILTER-Panel folgt, wie am Mac voreingestellt
  (`Bote`, kFolgtPanadapter).
- **Fehler behoben**: Bei ausgeschaltetem S-meter readout (Grundstand)
  rutschte SWR in der Frequenzzeile nach links neben „MHz“. In der
  Gegenprobe stand SWR 8 px neben MHz, jetzt rechts.

## Runde 85 — Spots je Quelle im ⚙ (05.12.)

Das Spots-Untermenü ist wählbar wie `PanadapterApplet::addSpotSourceMenu`:
neun Quellen in der Reihenfolge und mit den Namen des Spot Hub (DX
Cluster … Own decoder (FT8, RTTY)), dazu Show all und Hide all. Gefiltert
wird nur das Bild im Panadapter, die Spot List zeigt weiter alle. Grund:
alle sichtbar, wie die Vorgabe am Mac. Martin hat am Mac „Own decoder“
aus; die App übernimmt das nicht von selbst, weil sonst die FT8-Rufzeichen
ohne sichtbaren Grund fehlen würden. Die Gegenprobe mit der alten Fassung
fällt um.

## Runde 86 — ⚙ am BANDWIDTH FILTER (05.12.)

Das ⚙ im Panelkopf öffnet jetzt das Menü wie
`BandwidthFilterApplet::baueOptionsMenue`: „Passband scheme“ mit „Like
panadapter“ (Vorgabe, folgt dem Spectrum scheme), einem Trennstrich und
den sechs Schemata. Standard ist das kAccent-Glas des Panels. Vorher war
das ⚙ ohne Funktion.

## Runde 87 — ⚙ an S-Meter und SWR als Menü (05.12.)

Das ⚙ am S-Meter öffnete eine Regler-Tafel, am Mac ist es das Menü aus
`InstrumentApplet::buildContextMenu`: Source, Second reading, Shape,
Peak hold (Show, Hold kurz/mittel/lang, Reset) und Show frequency. Source
listet `readingsWithScale()`. Angehakt ist, was TCI liefert: am S-Meter
„RX: Signal Avg“ (`rx_sensors` kommt aus `SignalAvg`), am SWR „TX: SWR“.
Der Rest ist grau statt erfunden, ebenso Balken und Show frequency. Das
SWR-Instrument hat jetzt seine eigene Spitzenhaltung (am Mac wirkt
`forEachInstrument` nur im eigenen Applet); vorher war sein ⚙ ohne
Funktion. Die Gegenprobe mit der alten Fassung fällt um.

## Runde 88 — ⚙ nur, wo es Optionen gibt; ⚙ am Log (05.12.)

Am Mac zeigt `GridCellWidget::updateOptionsButtonVisibility` das ⚙ nur,
wenn das Applet `hasExtendedSettings()` meldet. FT8, Spots und Rotor
haben keine Optionen, die App zeigte dort ein totes ⚙. Das ist jetzt weg,
⤢ und ✕ bleiben. Das ⚙ am Log öffnet das Menü aus
`LogbookWindow::showOptionsMenu` mit den Abschnitten File, Online und
Window. Alle Einträge sind grau, weil die App nur die letzten zehn
Einträge kennt (`log_last:10`). Ein Export davon wäre kein Export des
Logs. Die Gegenprobe mit der alten Fassung fällt um.

## Runde 89 — ⚙ im Rufzeichenkopf von Rotor / Log (05.12.)

Das ⚙ neben QRZ und LOG war ohne Funktion. Jetzt öffnet es das Menü wie
`RotorLogbookPanel::zeigeOptionen`: den Abschnitt „Rotor / Log“, darin
„Show the rose“ (angehakt) und „Show the globe“, World image…, Rotor
setup…, Your locator…, Show QRZ photos und Open logbook…. Die App zeigt
nur die Rose. Alles andere gibt es nur am Mac, deshalb ist es grau. Die
Gegenprobe mit der alten Fassung fällt um.

## Runde 90 — Schrift und Farbe wie am Mac gemessen (06.12.)

Vergleich mit dem laufenden Longpath am Mac (Aufnahmen der Fenster, Farben
pixelgenau ausgelesen, Quelle StyleConstants.h / InstrumentPainter.cpp):

- Mono-Schrift: Longpath nimmt Menlo (`monoFont`), die App nannte
  `ui-monospace` zuerst und bekam damit SF Mono. Jetzt Menlo überall:
  `--mono`, Canvas, Instrumente und Stationsfeld.
- Fenstergrund am Notebook `kAppBg` #08080a statt #040405.
- Zeigerinstrumente: Teilung und Zahlen in `kTextScale` #7e7e85, normale
  Stärke (vorher #a0a0a6, halbfett). Die Rille ist `kButtonBg` #1a1a1e statt
  fast schwarz. Die Strichmaße stammen aus `paintTicks`: Hauptstrich 8/1,2,
  Nebenstrich 4/1,0, Zahl 22 innerhalb, mittig. Die Schriftgröße ergibt
  sich aus der tatsächlichen Skalierung des SVG.
- TX-Reiter: Rand 6 px wie `TxApplet`, vorher 19 px, weil sich Panelrand
  und Inhaltsrand addierten. „Leistung“, „Tune“ und „Mic“ stehen in
  normaler Stärke (`sliderRow`: 11 px, `kTextSecondary`).
- Kopf des Panadapters in der Systemschrift, 9 px halbfett, nicht in Mono.

Die Gegenprobe mit der alten Fassung fällt in allen sieben Punkten um.

## Runde 91 — Panelköpfe, Platten und Ränder wie am Mac (06.12.)

Am Mac malt der Kopf eines Fensters keinen eigenen Verlauf. Der Selektor
„WindowTitleBar { }“ greift wegen des Namensraums `Longpath::` nicht, wie
es `AppletFloatingWindow.cpp` für die Platte beschreibt. Sichtbar ist
deshalb die Fensterplatte (`paintWindowPlate`): `kGlassPanelTop` #17171b
oben, Verlauf nach unten bis `kGlassPanelBot` #0e0e10, mit Lichtkante. Am
Mac gemessen kommt dasselbe heraus.

- Alle Köpfe sind 22 px hoch (`kBarHeight`) und flach #17171b. Der
  Messingstrich ist 4 px breit (`kGripStripe`). Der Titel steht in 9 px
  halbfett, Laufweite 1,62 px, in `kLabelMid` #828288. Vorher hatten FT8,
  Spots und Combined 10 px in #a6a6ac und waren teils 24 px hoch.
- Die Zeigerinstrumente liegen auf dem Plattenverlauf, der Größengriff
  bleibt sichtbar. Das Panadapter-Fenster und der Combined-Körper sind
  `kAppBg` #08080a, wie am Mac gemessen.
- Ränder im Combined wie die Applets: RX 4 px (`RxApplet`), TX 6 px,
  Rotor/Log 10 px. Vorher addierten sich 12 px Panelrand dazu.

Die Gegenprobe mit der alten Fassung fällt um (RX-Rand 13 px, Köpfe
24 px/10 px, keine Platte).

## Runde 92 — Fußleiste wie am Mac (06.12.)

Gemessen an der laufenden App (FLEX-8400) und gelesen in
`MainWindow::buildStatusBar`. Dort steht links die Reihe der Schalter, dann
`addStretch(1)`, der Gerätekasten (`StationBlock`), wieder `addStretch(1)`,
rechts CAT | TCI | `SystemTile`.

- Der Gerätekasten steht mittig in der freien Luft. Vorher lehnte er links
  an den Schaltern.
- Die Zustandszeile der App („◆ gekoppelt“, Bild, Ton) steht nicht mehr in
  der Leiste, weil der Mac dort nur Luft hat. Der ganze Text steht im
  Hinweis des Kastens. Meldet die App eine Warnung, steht sie in Messing in
  der zweiten Zeile des Kastens. Dort führt der Mac „on · <Gerät>“.
- `SystemTile` hat zwei Zeilen: oben PA (nur wenn gemeldet), unten immer
  CPU. Beschriftung Menlo 9 px, Wert Menlo 11 px halbfett, gemessen #828288
  und #dcdce1. Die Auslastung des Mac kommt über TCI nicht an, darum steht
  der Strich, den der Mac vor der ersten Messung zeigt.
- Die Kacheln CAT und TCI sind 60 px breit (`setMinimumWidth(60)`), der
  Strich steht 6 px daneben (`setSpacing(6)`, fester Strich 1 px).
  Gemessen: App 886/952/959, Mac 890/955/962.

Die Gegenprobe mit der alten Fassung fällt um (kein `SystemTile`, Kasten
links).

## Runde 93 — TX-Reiter wie TxApplet (06.12.)

Gemessen am laufenden Combined-Fenster (Zoom auf den Kopf) und gelesen in
`TxApplet.cpp`, `AppletWidget::sliderRow`, `HGauge::paintReadout` und
`Style::sliderHStyle`.

- Der Messblock beginnt 5 px unter dem Kopf (vbox-Rand 5). Vorher lagen
  zusätzlich 8 px Abstand des Combined dazwischen.
- MOX und TUNE: ein `QVBoxLayout` mit festen Knöpfen ohne Stretch verteilt
  die freie Höhe gleichmäßig (Mac 34/103, App jetzt 35/104 mit 1 px Rand).
  Die Schalterreihe steht wie am Mac bei 139.
- Reglerzeilen 17 px statt 20 px.
- Links vom Griff wird keine Füllung gemalt, weil `sliderHStyle` keine
  sub-page kennt.
- Die Rinne von VORLAUF/SWR beginnt 4 px hinter der Beschriftung und endet
  4 px vor dem 62 px breiten Zahlenfeld, bündig mit den Reglern darunter.
- Die Kopfreiter sind 16 px hoch, TX/RX 30 px, Rotor / Log 69 px breit.
  Die Schrift der nicht gewählten Reiter ist #9a999f statt #c8ccd2.

Die Gegenprobe mit der alten Fassung fällt in allen sieben Punkten um.

## Runde 94 — Stehwelle und S-Meter wie NeedleInstrument (07.12.)

Martin: „S-Meter und Stehwelle sehen nach wie vor anders aus“ und „auch die
Ziffern sehen komplett anders aus“. Vorlage war diesmal kein Foto. Ich habe
`NeedleInstrument` selbst offscreen rendern lassen, mit einer vorübergehenden
Sonde, die nicht committet ist. Bild: `94-instrumente-wie-mac.png`.

- **Lampe hinter der Scheibe** (`paintBacklight`): Halbkreis mit Radius 1,15 R
  und gerader Unterkante auf Höhe des Drehpunkts, 0,13 → 0,05 → 0. Ohne
  Messwert hat sie die Stärke 0,85. Sie fehlte in der App; die Scheibe lief
  dort spitz zum Drehpunkt.
- **Glut** (`paintGlow`) mit 0,30 statt 0,16, nur mit Messwert.
- **Keine Schwellenmarke** bei 2,5: Der Mac zeichnet sie nicht
  (`paintTrough`, `Q_UNUSED`). LIM steht nur in der Fußzeile.
- **Zeiger** 2,2 statt 3,2 breit. Die Kante ist 1,4 breit, in `lighter(135)`
  und zur Seite der höheren Werte versetzt. **Nabe** mit Radius 5 und Strich 1.
- **Ohne Funkgerät** steht der Zeiger matt (0,30, kTextScale) am Anschlag
  (`setOffline`). Mit Gerät, aber ohne Messwert, bleibt er weg.
- **Wert** in kAmberText #d8a55f statt #ee9a34. **Beschriftung** in #7e7e85
  statt #909096.
- **Safari:** Die Skalenziffern standen dort mit etwa 14 statt 9 px, der
  Bogen war halb so breit. Die Schriftgröße misst jetzt die gezeichnete Box
  (`getBoundingClientRect` statt `contentRect`). Das svg bekommt das
  Seitenverhältnis der Mac-viewBox (314,5 : 182,5).
- **PK im schmalen Panel:** Statt „PI“ wird PK ganz ausgeblendet, wenn es
  nicht ganz passt.

Prüfstand: neuer Abschnitt 7b in `pruefe-notebook.mjs`. Die Gegenprobe mit
der alten Fassung fällt in 5 von 6 Punkten um. Das Seitenverhältnis stimmte
in Chrome schon vorher, der Safari-Teil ist dort nicht prüfbar.
