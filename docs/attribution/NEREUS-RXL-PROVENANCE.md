# NereusSDR Receive Leveler (RXL) — Longpath-Herkunftsnachweis

Dieses Blatt verzeichnet, was Longpath aus NereusSDRs Receive Leveler
übernommen hat, und in welcher Form. Vorbild ist
`NEREUS-ROUNDTABLE-PROVENANCE.md`.

Longpath **ist** ein Fork von NereusSDR (`boydsoftprez/NereusSDR`, © J.J.
Boyd, KG4VCF), siehe `CLAUDE.md`. Diese Übernahme zieht aus unserem
eigenen Upstream nach — dieselbe Lizenz (GPLv3). Der Leveler ist
NereusSDR-eigener Code (kein Thetis-, WDSP- oder AetherSDR-Anteil); er kam
mit PR #786 (`funsutton/feature/rx-leveler`, Brian Sutton, W4KZO) und den
Folgeänderungen von J.J. Boyd in Release v2026.12.0.

Stand: Merge `9f67ed048` (PR #786).

## Was übernommen wurde

| Pfad | Form |
| --- | --- |
| `src/core/dsp/RxLeveler.{h,cpp}` | übernommen; Namensraum `Longpath`, `RADE2_L` entfällt (Longpath kennt nur `RADE_U`/`RADE_L`), Longpath-Kopf, Upstream-Verlauf wörtlich (Brian Sutton W4KZO, J.J. Boyd KG4VCF) |
| `src/core/dsp/RxStationGate.{h,cpp}` | übernommen; Namensraum, Longpath-Kopf; Hinweis, woher Longpath die Messwerte nimmt |
| `src/core/dsp/RxPassbandVoice.{h,cpp}` | übernommen; Namensraum, Longpath-Kopf |
| `tests/tst_rx_leveler.cpp`, `tests/RxLevelerSynth.h`, `tests/RxWeakStationModel.h` | übernommen; Namensraum, Umgebungsvariable `LONGPATH_RXL_MATRIX` |
| `tests/tst_audio_engine_rx_leveler.cpp` | angepasst (siehe unten) |

Verdrahtet (Longpath-Dateien, in denen der Upstream-Gedanke steht, nicht
der Upstream-Text): `WdspTypes.h` (`RxLevelerMode`), `SliceModel`
(sieben Eigenschaften, Speichern unter `Slice<N>/RxLeveler*`),
`AudioEngine::rxBlockReady`, `RadioModel` (Veröffentlichen, Sendercheck,
Rücksetzzähler), `RxApplet` (Knopf RXL + Anzeige), Setup → DSP → AGC/ALC
(Abschnitt „RX Leveler“, Tooltips wörtlich aus dem Upstream), `MainWindow`
(Panadapter-Bins für die Durchlass-Stimme).

## Abweichungen, weil Longpath anders gebaut ist

- **AF-Pegel.** Upstream gibt AF erst im Mischer dazu; in Longpath steckt
  er schon im Block (WDSP `PanelGain1`, `RxChannel::setAfGain`). Der
  Leveler arbeitet darum auf Block ÷ AF und gibt AF danach wieder dazu.
  Bei AF ≤ 0,001 geht der Block unverändert durch.
- **Takt.** Upstream hängt am `SliceMeterPump`; Longpath hat keinen und
  nimmt einen eigenen 100-ms-`QTimer`, der nur läuft, solange eine Scheibe
  RXL eingeschaltet hat.
- **Messwerte.** S-Meter-Mittel und ADC-Spitze aus dem eigenen
  WDSP-Kanal der Scheibe (`RxChannel::getMeter`), Rauschboden aus dem
  `NoiseFloorTracker` des Stroms, Übersteuerung aus dem
  `StepAttenuatorController`.
- **Ort der Bedienung.** Upstream zeigt RXL in der VFO-Flagge; Longpath
  im RX-Applet neben Noise Reduction (Rechtsklick öffnet AGC/ALC).
- **Speichern.** `RadioModel::scheduleSettingsSave` sichert nur die aktive
  Scheibe; RXL schreibt seine sechs Schlüssel selbst
  (`SliceModel::saveRxLevelerSettings`).
- **Großer Block.** Longpath teilt Blöcke in `rxBlockReady` nicht in
  Stücke; der Prüfstand prüft den großen Block als Ganzes.

## Nicht übernommen

- iOS (`ios/`), Remote-/Core-Rolle, Spiegelung, Daemon, Station-Link —
  gibt es in Longpath nicht.
- `tests/tst_vfo_widget_rxl_tag.cpp` (keine RXL-Marke in der VFO-Flagge),
  die RXL-Ergänzung in `tst_dsr_rewind` (keine zurückgespulten Aufnahmen),
  der Remote-Fall in `tst_audio_engine_rx_leveler`.
- RXL in den Empfangsprofilen (`RxProfileManager`): bewusst offen, Sache
  des Betreibers.

## Lizenz

NereusSDR und Longpath stehen beide unter GPLv3 (Wurzel-`LICENSE`). Die
Verlaufsvermerke in den übernommenen Dateien bleiben wörtlich stehen.
