# NereusSDR PureSignal auf zwei Empfängern — Longpath-Herkunftsnachweis

Dieses Blatt verzeichnet, was Longpath aus NereusSDRs Regel
`P1CodecStandard::hermesHasTwoReceivers` übernommen hat. Vorbild ist
`NEREUS-RXL-PROVENANCE.md`.

Longpath **ist** ein Fork von NereusSDR (`boydsoftprez/NereusSDR`, © J.J.
Boyd, KG4VCF), siehe `CLAUDE.md`. Dieselbe Lizenz (GPLv3). Die Regel ist
NereusSDR-eigen; Thetis hat keine (es wählt die Empfängerkarte allein nach
dem Modell, `console.cs:8387-8392` / `8461-8464` [v2.10.3.15]).

Stand: Release v2026.12.0, Commits

| Commit | Datum | Autor | Inhalt |
| --- | --- | --- | --- |
| `9a62720e8` | 2026-11-19 | Brian Sutton (W4KZO), KI-gestützt über xAI Grok | frühe Hermes-/ANAN-10/100-Firmware öffnet PureSignal auf zwei Empfängern |
| `c4f815cf4`, `eb2448255`, `92bc052da`, `192fe9774` | 2026-11-22 bis 2026-11-26 | J.J. Boyd (KG4VCF), KI-gestützt über Claude Code | N1GP-Tag, Codes 14–19, Umbenennung, Zitat der TAPR-Notizen |
| `0be988032` | 2026-12-02 | J.J. Boyd (KG4VCF), KI-gestützt über Claude Code | Hermes-II-Board-Byte und Code 13 (TAPR ANAN-10E v1.3); Regel in die `.cpp` |

## Was übernommen wurde

| Pfad | Form |
| --- | --- |
| `src/core/codec/P1CodecStandard.{h,cpp}` | Endstand von `0be988032`: `setProtocol1FirmwareVersion`, `setDiscoveredBoard`, `hermesHasTwoReceivers`, die Grenzen 13 / 20, die Weiche in `applyPureSignalDdcConfig` (ANAN-G2E bleibt auf vier). Funktionskommentar wörtlich, „NereusSDR“ als Programmname durch „Longpath“ ersetzt |
| `src/core/P1RadioConnection.cpp` | `selectCodec` reicht Firmware-Code und Board-Byte an den Codec, mit Log-Zeile |
| `src/core/P1RadioConnection.h` | Testnähte `setDiscoveredRadioForTest`, `codecForTest` |
| `tests/tst_p1_puresignal_ddc_freq.cpp` | Fall 11 (`twoReceiverRadio_setAsHermesModel`) wörtlich; Fall 12 neu (siehe unten) |

Die Firmware-Fakten (TAPR OpenHPSDR-Firmware `@e7c6584`, piHPSDR
`@4aa95c5`, deskHPSDR `@f3d857c`) sind mit übernommen und in Longpath
**nicht** erneut an den Quellen nachgelesen; sie stehen in
`GATEWARE-PROVENANCE.md` und `DESKHPSDR-PROVENANCE.md`. Die piHPSDR-Stellen
(`old_discovery.c:342-343`, `old_protocol.c:825-830, 864-869, 969-974`,
`radio.c:158-165` @4aa95c5) stehen nur im Funktionskommentar; Longpath hat
kein eigenes piHPSDR-Blatt.

## Abweichungen, weil Longpath anders gebaut ist

- **`applyDdcAssignment` bleibt, wie es ist.** Upstream hat seit „Plan
  Task 11“ (2026-09-24) eine Empfängerkarte je Modell und schaltet dort
  dieselbe Weiche. Longpath hat diese Aufteilung nicht; auf Protokoll 1
  steuert hier allein `applyPureSignalDdcConfig` → `ReceiverManager` →
  `P1RadioConnection::applyPsDdcConfig` den Draht.
- **Prüfstand.** `tests/tst_p1_ddc_layout_per_model.cpp` gibt es in
  Longpath nicht (gehört zu Task 11). Seine Tabelle (sechs Modelle ×
  vierzehn Meldungen) prüft Fall 12 in `tst_p1_puresignal_ddc_freq` gegen
  `applyPureSignalDdcConfig`: Empfängerzahl und Paar (DDC0/DDC1 gegen
  DDC2/DDC3) in allen PS-/MOX-Lagen.

## Lizenz

NereusSDR und Longpath stehen beide unter GPLv3 (Wurzel-`LICENSE`). Die
Verlaufsvermerke stehen mit Namen in den Köpfen der geänderten Dateien.
