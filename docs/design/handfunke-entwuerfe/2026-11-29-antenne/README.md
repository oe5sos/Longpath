# Antenne wechseln in der App (2026-11-29)

Neuer Longpath-Befehl `antenna:` (TciServer.cpp): `antenna_list:` nennt die Antennen des Geräts
(Flex: ihre eigene `ant_list=`/`tx_ant_list=`, OpenHPSDR: wie das Aufklappfeld im Panadapter),
`antenna_rx:`/`antenna_tx:` schalten über die Scheibe (dieselbe Stelle wie die Kopfleiste),
`antenna_ist:` geht bei jeder Änderung an alle Clients. Die Sendeantenne schaltet beim Senden nicht um.

Echte Seite gegen `attrappe.py` (Listen einer Flex 8400), je Blatt vier Zustände:
zu · offen · beim Senden · altes Longpath (`--ohne-antenne`).

* **A** – eine Pille mit RX und TX, ein Tipp öffnet die Auswahl mit beiden Reihen. **Gebaut.**
* **B** – zwei Pillen RX und TX, je eine eigene Auswahl.
* **C** – keine Auswahl, beide Reihen fest im Feld.

Gewählt A: eine Pille ist so schmal wie eine Band-Pille, zeigt auf einen Blick, ob RX und TX
auseinanderliegen, und die Auswahl hat beide Reihen beisammen. B braucht zwei Wege für eine Frage,
C kostet am Telefon zwei volle Zeilen für etwas, das man selten umstellt.
Am Desktop ist die obere Leiste voll; dort steht die Pille als Zeile „Antenne" in „Combined".

Gebaut: `gebaut-iphone.png` (umgeschaltet RX_A/ANT2 · `--sendet 3` · `--ohne-antenne`),
`gebaut-desktop-1400.png`.
