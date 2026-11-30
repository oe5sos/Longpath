# Bandspeicher in der App (2026-11-30)

**Vorher:** Ein Banddruck in der App schickte eine feste Bandmitte als
`vfo:` (40 m → 7.100). Longpath vergaß damit, wo man war. Wer auf 40 m bei
7.185 LSB stand und kurz auf 20 m ging, landete beim Zurückgehen wieder
auf 7.100.

**Jetzt:** Die App schickt `band:<trx>,<band>;`. Longpath nimmt dafür
denselben Weg wie die Bandtaste am Mac (`MainWindow::bandUmschalten`):

- Bandstapel,
- Digi-Nachziehen,
- Bandplan.

Ein anderes Band führt zur letzten Stelle dort, mit Frequenz,
Betriebsart und Filter. Ein Druck auf dasselbe Band führt zum nächsten
Eintrag im Stapel.

Wohin es ging, zeigt die App unten im Wasserfall für 2,5 s an,
z. B. „20m: 14.250 USB · 1 of 1“. Es ist dieselbe Zeile, die der Mac als
Hinweis zeigt.

![Bandtaste am iPhone](bandtaste-iphone.png)

## Draht

| App → Longpath | Antwort |
| --- | --- |
| `band:0,40;` (auch `40m`) | `band_ok:0,40m;`, danach `vfo:`/`modulation:` wie immer |
| unbekanntes Band, GEN | `band_err:0,unbekanntes band 99;` |
| Scheibe gesperrt | `band_err:0,gesperrt;` |
| (an alle, bei jedem Stapelsprung, auch vom Mac) | `band_stapel:0,40m: 7.185 LSB · 5 of 6;` |

Ein älteres Longpath ohne `band:` antwortet nicht. Die App nimmt dann
nach 800 ms die alte Bandmitte und bleibt bis zur nächsten Verbindung
dabei.

## Offen

- Am Gerät ungeprüft.
- Am iPhone bricht die Kopfzeile bei fünfstelliger Frequenz
  („14.250.000“) „20 m“ und „48 kHz“ auf zwei Zeilen. Das ist auch auf
  main so und gehört nicht zu dieser Änderung.
