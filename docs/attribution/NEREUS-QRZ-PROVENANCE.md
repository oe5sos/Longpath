# NereusSDR QRZ-Abfrage — Longpath-Herkunftsnachweis

Dieses Blatt verzeichnet, was Longpath aus NereusSDRs QRZ-Abfrage
übernommen hat und in welcher Form. Vorbild sind
`NEREUS-ROUNDTABLE-PROVENANCE.md` und das RXL-Blatt.

Longpath **ist** ein Fork von NereusSDR (`boydsoftprez/NereusSDR`, © J.J.
Boyd, KG4VCF), siehe `CLAUDE.md`. Diese Übernahme zieht aus unserem
eigenen Upstream nach, unter derselben Lizenz (GPLv3). Die QRZ-Abfrage ist
NereusSDR-eigener Code („NereusSDR-original“, ohne Thetis-, WDSP- oder
AetherSDR-Anteil). Sie kam mit PR #824 (`funsutton/feat/qrz-lookup`,
Brian Sutton, W4KZO) und den Folgeänderungen von J.J. Boyd (KG4VCF) in
Release v2026.12.0.

Stand: Merge `5948bb241` (PR #824) und `59c59eb59`.

## Was übernommen wurde

Longpath hatte schon einen QRZ-Client (aus AetherSDR), den QRZ-Kontodialog
mit Passwort im Schlüsselbund, den Rufzeichen-Zwischenspeicher, das
Stationsfoto und den Rotor im Rotor/Log-Panel. Upstream wurde darum
**in diese Teile hinein** übernommen. Ein zweiter Client oder ein zweiter
Passwortspeicher wurde nicht gebaut.

| Pfad | Form |
| --- | --- |
| `src/core/QrzClient.{h,cpp}` | **erweitert** um Upstream-Teile aus `src/gui/qrz/QrzClient.{h,cpp}`: Passwort und Abfrage von Hand prozentkodiert (`qrzEncodeQuery`, „+“ und „%41“), feste Fehlertexte ohne URL (`qrzNetworkErrorText`), `signIn`, Sitzung wiederherstellen (`restoreSession`), Erneuern nach Session Timeout genau einmal und nie bei „Connection refused“, abgeschnittene oder unlesbare Antwort gilt als Fehler, Hinweis für Nicht-Abonnenten, Zwischenspeicher je Rufzeichen (`cached`, `noticeFor`, `clearCache`; geleert bei Abmelden und Namenswechsel), Generationswächter gegen Antworten zu alten Zugangsdaten, Prüfnaht `setTransportForTest` / `setEndpointForTest`. Der AetherSDR-Kopf bleibt; der NereusSDR-Block steht darunter |
| `src/core/CallsignInfo.h`, `src/core/CallsignCache.cpp` | erweitert um `attn`, `addr1`, `zip`, `p_call`, `qslmgr` (die Felder, die Upstreams Karte zeigt) |
| `src/core/QrzBeam.{h,cpp}` | übernommen aus `src/core/QrzBeam.{h,cpp}`: Position (lat/lon vor Locator-Mitte, 0/0 gilt als leer), Peilung kurz/lang, Entfernung, `aimText`. Rechnet mit Longpaths `BeamHeading` und `Maidenhead` |
| `src/gui/applets/QrzApplet.{h,cpp}` | übernommen aus `src/gui/applets/QrzApplet.{h,cpp}`, angepasst (siehe unten) |
| `tests/tst_qrz_lookup.cpp` | übernommen und angepasst an Longpaths API (siehe unten) |

Verdrahtet (Longpath-Dateien, in denen der Upstream-Gedanke steht, nicht
der Upstream-Text): `MainWindow` (Panel „QRZ“ im Applet-Bereich und im
Sichtbarkeitsregler, `showQrzLookup` / `showQrzPanelLookup` über
`routeQrzLookup`), `SpectrumWidget`, `SpotHubDialog` und
`FreeDVReporterDialog` (Menüpunkt „Lookup on QRZ“ geht ins Panel, ohne
Zugangsdaten wie bisher in den Browser), `RotorLogbookPanel`
(`dreheAufPeilung`, `rotorVerbunden` für Turn beam).

## Abweichungen, weil Longpath anders gebaut ist

- **Ein Client.** Das Panel nutzt den QrzClient des Fensters, also
  denselben wie das Rotor/Log-Panel und das Logbuch. Es gibt eine
  Sitzung, einen Zwischenspeicher und ein Konto. Signale tragen das
  Rufzeichen (`lookupSucceeded(call, info)`), und das Panel zeigt nur
  Antworten auf eigene Fragen.
- **Passwort und Sitzungsschlüssel nur im Schlüsselbund.** Upstream legt
  beides in den Einstellungen ab (`Qrz/Password`, `Qrz/SessionKey`,
  unverschlüsselt). Longpath nimmt `CredentialStore` (`qrz.password`,
  `qrz.session`). Der Benutzername bleibt unter `QrzUsername`, wo ihn der
  Kontodialog schon hatte. „Remember password“ ist ab Werk aus; beim
  Abhaken wird das Passwort sofort gelöscht.
- **Kein Anmelden beim Zeigen.** Ein gemerktes Konto meldet sich bei der
  ersten Abfrage an, wie überall in Longpath.
- **Foto.** Nur aus dem XML-`<image>`, über Longpaths `StationPhoto`
  (nur https, Größengrenze, Plattenspeicher). Die Rufzeichenseite wird
  nicht abgegriffen; fehlt das Bild, steht der Grund an seiner Stelle.
- **Turn beam** geht als Signal an den Rotor des Rotor/Log-Panels
  (`turnBeamRequested`) statt an einen `RotorCommandSink`. Ist kein Rotor
  verbunden, ist der Knopf ausgegraut, und der Grund steht darunter.
- **Hausstil.** Kein kräftiges Rot und kein Auswahlblau; Warnungen in
  `kAmberWarn`. Konto und „Stay logged in“ liegen hinter dem ⚙ im
  Panelkopf, der Einklapppfeil liegt ebenfalls im Kopf. Unter 380 px Breite
  rutscht das Foto unter den Text. Ein unbekannter Wert wird als „——“
  angezeigt.
- **Prüfstand.** Gecachte Antworten kommen erst im nächsten
  Schleifendurchlauf. Eine leere Abfrage löst kein Signal aus. Die
  Entfernung FN31pr→JO65 darf wegen R = 6371 km einige km abweichen.

## Nicht übernommen

- `SpotBeamTurner`, `QrzBeam::awaitPosition` und `QrzClient::lookupQuietly`:
  Longpaths Rotor/Log-Panel steuert den Rotor bei Spots schon über die
  QRZ-Position. Die entsprechenden Prüffälle entfallen mit.
- `RotorCommandSink` und die Core-/Remote-Rolle gibt es in Longpath nicht.
- Die Prüffälle „plain-http photo“ und „photoVisible“: Das prüft
  Longpaths `StationPhoto` selbst.

## Lizenz

NereusSDR und Longpath stehen beide unter GPLv3 (Wurzel-`LICENSE`). Die
Urheber- und Verlaufsvermerke stehen wörtlich bzw. verdichtet mit Namen
in den Köpfen der übernommenen Dateien.
