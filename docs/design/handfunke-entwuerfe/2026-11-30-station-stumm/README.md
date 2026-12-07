# Lautsprecher der Station aus der App (2026-11-30)

**Vorher:** Der AF-Regler der App regelt nur das Telefon. Den Lautsprecher
am Mac konnte die App nicht stummschalten. Longpath nahm `mute:true;` zwar
an, setzte aber nur einen Merker, den niemand las.

**Jetzt:** Rechts neben AF sitzt ein Lautsprecherknopf. Er schaltet am Mac
den Hauptausgang stumm, also denselben Schalter wie dort der
Lautsprecherknopf. Wie Thetis `MUT` (`Audio.MuteRX1`) betrifft er nur den
Lautsprecher am Mac. Der Ton zur App zweigt in Longpath vorher ab und
läuft weiter.

- **Stumm:** gelb wie jede aktive Pille, durchgestrichen.
- **Laut:** ruhig, mit Schallwellen.
- **Am Mac geschaltet:** Die App sieht es sofort (`mute:` an alle
  Clients).

| iPhone, laut | iPhone, stumm |
| --- | --- |
| ![](iphone-laut.png) | ![](iphone-stumm.png) |

![Notebook](notebook.jpg)

Am Gerät ungeprüft.
