# WSPR-Dekoder (wsprd) — Herkunft und Umfang

**Übernommen am:** 2026-12-13, aus dem Schwesterprojekt Zeus
(`zeus-station-engine/native/wspr`, Commit `6421c23`).

Betreiber, 2026-12-13: „was wäre im Bereich digitale Betriebsarten noch
wichtig und sinnvoll und wäre als Open Source einfach verfügbar" — nach
FT8/FT4 (ft8_lib), CW (ggmorse), RTTY und dem PSK-Reporter-Client fehlte
nur noch WSPR. Zeus hat die Arbeit gemacht; hier wird sie übernommen,
nicht neu geschrieben.

## Was liegt hier

| Pfad | Herkunft | Lizenz |
| --- | --- | --- |
| `vendor/` | [pavel-demin/wsprd](https://github.com/pavel-demin/wsprd) @ `8aa903085479910c77de95f7e7c178f66a245ed3` — der kleinste baubare Auszug des WSJT-X-`wsprd`, Byte für Byte | GPL-3.0-or-later, © 2001–2018 Joe Taylor (K1JT), Steven Franke (K9AN); `pffft.*` © Julien Pommier, BSD-artig |
| `zeus_wspr.h`, `zeus_wspr_decode.c`, `osdwspr_stub.c` | Zeus (KB2UKA, N9WAR), Hülle um `wsprd`: schreibt den Slot als WAV, ruft den Dekoder, liest `wspr_spots.txt`, räumt auf | GPL-2.0-or-later (Longpath ist GPL-3, die Kombination GPL-3.0-or-later) |
| `wsprd-NOTICE` | Lizenzkopf von `wsprd.c`, wie bei Zeus mitgeliefert | — |

Nicht übernommen: Zeus' C#-Teil (`Station.Engine.Hosting/Wspr`), das
Rundlauf-Programm (`test/zeus_wspr_roundtrip.c` — `tests/tst_wspr.cpp`
macht dasselbe in Longpaths Prüfstand), das Fortran-OSD (`osdwspr.f90`,
bleibt aus; `osdwspr_stub.c` füllt das Symbol).

## Änderungen am Upstream

**Keine.** `vendor/` und die drei Zeus-Dateien sind unverändert. Das
`main()` von `wsprd.c` wird beim Bau per `-Dmain=wsprd_cli_main`
umbenannt (CMakeLists.txt), damit die Hülle es aufrufen kann.

## Wie es läuft

`wsprd` hält globalen Zustand und liest sein Fenster aus einer Datei.
Die Hülle schreibt jeden Slot als `YYMMDD_HHMM.wav` (12 kHz, 16 bit) in
einen Datenordner, ruft den Dekoder und räumt alles weg — bis auf
`hashtable.txt`, damit gehashte Rufzeichen (`<OE5SOS>`) über Fenster
und Neustarts hinweg aufgelöst werden. Aufrufe sind mit einem Mutex
serialisiert. Der Dekoder legt rund 0,8 MB auf den Stack; macOS gibt
Nebenfäden nur 512 KB, darum läuft jeder Aufruf in `core/WsprDecoder`
auf einem eigenen Faden mit 16 MB.

## Windows

Der Dekoder nutzt POSIX-`getopt` und `unistd.h`; MSVC hat beides nicht,
und die Hülle bricht dort mit `#error` ab. Darum wird die Bibliothek
**unter MSVC nicht gebaut** (`LONGPATH_HAS_WSPR` fehlt dann), das Applet
meldet „WSPR is not built into this version", und die Prüfstände
überspringen sich. Unter MinGW-w64, macOS und Linux wird gebaut.

## Was Longpath damit tut — und was nicht

**Nur Empfang.** Kein Senden, kein Hochladen zu wsprnet.org. Beides ist
eine eigene Entscheidung des Betreibers (Sendeleistung und Rufzeichen
gehören nicht ungefragt ins Netz).
