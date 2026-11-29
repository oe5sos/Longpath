# App: drei Fassungen – Handy, Tablet, Notebook (Blätter, 2026-11-29)

Bisher kennt die App zwei Fassungen: unter 900 px „Ein Schirm“ (Telefon) und ab
900 px das Raster aus `desktop.js`. Ein iPad bekommt hochkant also die
Telefonfassung in die Breite gezogen und quer das Notebook-Raster, in dem die
Pillenleiste überläuft (LOCK und NB übereinander, AGC/SQL abgeschnitten) und der
Panadapter schmal wird.

Alle Bilder sind die **echte Seite gegen `attrappe.py`** (Port 50131), nur
umgestellt (`entwurf-umbau.js`, wird nicht ausgeliefert). Es steht also nur da,
was die Seite über TCI wirklich bekommt; die Spot-Liste am Notebook kommt aus
denselben `spot_zeile:`-Meldungen, mit denen die Seite die Spots ins Bild malt.

## Vorschlag für die Grenzen

| Fassung  | Breite        | Zeiger                         |
|----------|---------------|--------------------------------|
| Handy    | < 700 px      | grob: Tippflächen 44 px        |
| Tablet   | 700–1199 px   | grob: Tippflächen 44 px (Pillen in der Leiste 40 px) |
| Notebook | ≥ 1200 px     | fein: wie heute                |

Die Tippflächen richten sich nach `pointer: coarse`, nicht nach der Breite – ein
Touch-Notebook bekommt sie also auch, ein schmales Mac-Fenster nicht.

## Vorher (heutiger Stand)

* `00-vorher-handy-393x852.png` – iPhone, „Ein Schirm“; bleibt so.
* `01-vorher-tablet-hochkant-820x1180.png` – iPad hochkant: Telefonfassung breitgezogen, Instrumente riesig, unten läuft es aus dem Bild.
* `02-vorher-tablet-quer-1180x820.png` – iPad quer: Notebook-Raster, Pillenleiste läuft über, Panadapter schmal, unten viel leer.
* `03-vorher-notebook-1440x900.png` – MacBook: Log halb leer, rechts und links unten ungenutzter Platz.

## Tablet hochkant (820 × 1180)

* `tablet-hochkant-A.png` – **A „Telefon, breit gestellt“**: gleiche Reihenfolge wie am Handy, Bild größer, Instrumente kleiner, die Felder zweispaltig (links Betriebsart/Band/Filter, rechts Schritt/RIT/AF·PWR/Rotor offen) – passt ohne Scrollen auf einen Schirm.
* `tablet-hochkant-B.png` – **B „Bild links, Bedienung rechts“**: Panadapter, Instrumente und FT8-Liste (offen) links; Frequenz und alle Pillen als Spalte rechts, wie „Combined“ am Mac.

## Tablet quer (1180 × 820)

* `tablet-quer-A.png` – **A „Zwei Spalten“**: Bild breit links, darunter Instrumente und FT8; rechts Kopf, Combined, alle Pillen als Block (5 je Reihe, groß), AF/PWR, Rotor, Mikrofon. Keine Pillenleiste mehr oben.
* `tablet-quer-B.png` – **B „Notebook-Raster, verdichtet“**: wie das Notebook, aber die Pillenleiste bricht in zwei Zeilen um, das Log steckt hinter dem LOG-Knopf, Instrumente zwei nebeneinander.
* `tablet-quer-C.png` – **C „Pult“**: Bild über die ganze Breite oben, darunter drei Felder – Instrumente + FT8 | alle Pillen | Kopf, Combined, AF/PWR.

## Notebook (1440 × 900, ab 1200 px)

* `notebook-verbessert.png` – das bestehende Raster, Leerraum genutzt: Log nur so hoch wie seine Zeilen, darunter FT8 und **neu eine Spot-Liste** (Rufzeichen, Frequenz, Betriebsart, Quelle, Alter); rechts die Rotorscheibe offen mit Eingabe „Rufzeichen oder Locator“; Sendeleiste unter der linken Spalte.

Handy: keine Änderung.

## Gewählt und gebaut (29.11.)

Martin: „entscheide selbst“. Gewählt: **Tablet hochkant A**, **Tablet quer A**,
Notebook wie im Blatt, Grenzen 700 / 1200 px. Begründung: A behält am Tablet
hochkant die Telefon-Reihenfolge (nichts Neues zu lernen) und passt auf einen
Schirm; quer A gibt dem Bild die meiste Breite und hat keine überlaufende Leiste.

Gebaut in `desktop.js` (drei Fassungen, Wechsel ohne Neuladen) und `stil.css`.
`gebaut-handy.png`, `gebaut-tablet-hochkant.png`, `gebaut-tablet-quer.png`,
`gebaut-notebook.png` zeigen die App gegen `attrappe.py --rotorfrei --rotorstand 255`.
Am Notebook stimmt ein Tipp auf eine Zeile der Spot-Liste ab wie ein Tipp auf die Marke im Bild.
