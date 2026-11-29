# App: Rotor-Bereich neu (Blätter, 2026-11-29)

Martin: „rotor layout gefällt mir nicht, da hatten wir ein anderes“, „das layout
links vom kompass muss auch geändert werden“, „ist außerdem von der größe her
kleiner“.

Echte Seite gegen `attrappe.py --rotorfrei --rotorstand 255`, umgestellt mit
`entwurf-umbau.js` (wird nicht ausgeliefert). Nur Daten, die die Seite über TCI
bekommt (S-Meter, `tx_sensors`, Rotorstand, `rotor_peilung`).

## Vorher: 26.11. (`ad49c7e24`) gegen heute (`origin/main` `eb7748012`)

* `00-vorher-2611-iphone-rotor-offen.png` / `01-heute-iphone-rotor-offen.png` – aufgeklapptes Rotorfeld: am 26.11. Scheibe + Grad + RICHTUNG WÄHLEN/STOP; heute kommt darunter die Zeile „RUFZEICHEN ODER LOCATOR“ + PEILEN (#543). Die Scheibe im Feld ist noch die alte dünne, nicht der gewählte Kompass im S-Meter-Stil.
* `02-vorher-2611-notebook.png` / `03-heute-notebook-rotor-offen.png` – MacBook 1440, dasselbe in der rechten Spalte.
* Die zugeklappte Instrumentenzeile ist am 26.11. und heute bildgleich; der Kompass darin ist am iPhone ~72 pt breit.

## Varianten (Zeile neu, Kompass größer, Eingabe als Blatt)

In allen dreien verschwindet das Rotorfeld aus dem Seitenfluss; ein Tipp auf den
Kompass öffnet das Blatt `rotor-blatt-*.png`: großer Kompass im S-Meter-Stil
(240 pt), STOP, Eingabe „Rufzeichen oder Locator“ + PEILEN, darunter die Peilung
mit KURZ/LANG wie in der FT8-Liste, SCHLIESSEN. Das SWR-Zeigerinstrument entfällt
(es zeigt nur beim Senden etwas); SWR, PWR und ALC stehen als Wertchips.

* `rotor-A-iphone.png` / `rotor-A-notebook.png` – **A „drei Spalten“**: S-Meter | SWR/PWR/ALC übereinander | Kompass groß (~120 pt statt 72).
* `rotor-B-iphone.png` / `rotor-B-notebook.png` – **B „zwei gleich große Rundinstrumente“**: S-Meter und Kompass nebeneinander, je halbe Breite; SWR · PWR · ALC als eine Zeile darunter.
* `rotor-C-iphone.png` / `rotor-C-notebook.png` – **C „Kompass rechts über zwei Zeilen“**: links S-Meter über der Messzeile SWR · PWR · ALC, rechts der Kompass über die ganze Höhe.
* `rotor-blatt-iphone.png` / `rotor-blatt-notebook.png` – das Blatt nach Tipp auf den Kompass (hier mit JA1QRS gepeilt, LANG 222° vorgewählt).

Gebaut wird nach Martins Wahl. PR #550 (Filterkanten in `stil.css`) bleibt unberührt.

## Gewählt und gebaut (29.11.)

Martin: „entscheide selbst“. Gewählt: **C** – der Kompass bekommt die meiste
Fläche (156 pt am iPhone statt 72), das S-Meter bleibt groß, SWR · PWR · ALC
stehen als eine Zeile. Das Blatt hat die große Scheibe jetzt im selben Stil
wie der Kompass (`kompassRund`), Antippen wählt weiter eine Richtung
(gestrichelt), gedreht wird mit „AUF … DREHEN“ oder KURZ/LANG. SCHLIESSEN oder
Esc schließt. `gebaut-blatt-*.png`.
