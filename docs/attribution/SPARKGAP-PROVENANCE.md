# SparkGap Provenance — Longpath port inventory

Dieses Blatt führt, was Longpath aus **SparkGap** übernommen hat.

Longpath steht unter GPLv3 (Wurzel-`LICENSE`). SparkGap ebenfalls — die
Lizenzdatei wurde **selbst gesehen**: `LICENSE` im Repository ist der
GPLv3-Text („GNU GENERAL PUBLIC LICENSE, Version 3, 29 June 2007“,
gelesen am 2026-12-02). Es gibt keinen Lizenzkonflikt.

## Upstream

- **Projekt:** SparkGap (früher OpenSkimmer) — offener Skimmer für CW,
  RTTY, FT8/FT4 und, experimentell, SSB-Sprache
- **Quelle:** <https://github.com/hotairfred/SparkGap>
- **Stand:** `voice/voice_spot.py` @ `561e1373e` (2026-11-14)
- **Geholt:** 2026-12-02, nur diese eine Datei (über die GitHub-API)
- **Sprache:** Python

SparkGap trägt keine Lizenzköpfe je Datei. Die Herkunft steht darum in
den Longpath-Dateien auf Projektebene (Projekt, Adresse, Lizenz, Datei,
Commit), wie bei AetherSDR (`HOW-TO-PORT.md` Regel 6).

## Was übernommen ist

| Longpath-Datei | SparkGap-Quelle | Stand | Portiert | Anmerkung |
|---|---|---|---|---|
| `src/asr/RufzeichenLeser.h`, `.cpp` | `voice/voice_spot.py` — die Tabellen `NATO`, `ALT`, `DIGITS`, `TENS`, `STUB_OK`, `CQ_QUALIFIERS`, `CALLER_BEFORE`/`CALLER_AFTER`, `RUNNER_AFTER`, `SELF_ID`; `tokens()`, `unit()`, `units()`, `calls_in()`, `after_cq()`, `self_id()`, `nato_fragment()`, `stub()`, `asks_for_call()`, `runner_hits()` (Fassung `STRICT`), `copies_needed()`, das Zusammenzählen der Lesungen in `main()` (`POOL_KHZ`, `POOL_S`), das Lesen der MASTER.SCP (`scp_calls()`) | `561e1373e` | 2026-12-02 | Python → C++/Qt, zeilengetreu, die Kommentare des Originals stehen an den Tabellen und Regeln. |

## Was bewusst NICHT übernommen ist

- **Wortwahrscheinlichkeiten** (`WORD_MIN`, `unsure()`, `word_probs()`):
  Longpaths Erkenner gibt je Durchgang nur eine Zuversicht zurück
  (`IAsrBackend`). Die Schranke je Durchgang (`MIN_LOGPROB`) gilt; die
  Zuversicht ist `exp(avg_logprob)` und wird zurückgerechnet.
- **Regeln über mehrere Träger**: `outvoted()`/`variant()`/`cut_off()`,
  `dominant()`, `caller_on_owned()`, `same_spot()`, `worked_calls()`.
  Longpath hört in dieser Stufe eine einzige Frequenz.
- **Die FCC-Liste** (`fcc_calls.py`, `us_call_ok()`, die 1x1-Regel).
  Ohne sie verhält sich `copies_needed()` wie im Original mit
  `fcc is None`.
- **Die Stimmensuche im Band** (`voice_detect.py`), der Live-Läufer
  (`live_voice.py`) und der Flex-Rekorder (`flex_record.py`).

## Abweichungen

- `Mitschrift::feed()` gibt zusätzlich jedes gelesene Rufzeichen mit
  seiner Rolle zurück (`gehoert`). Das Original gibt nur die Lesungen
  des CQ-Rufers zurück und wirft die Anrufer weg; in Longpath sind
  gerade sie die „Kontrolle neben dem Callfeld“.
- Nach einer Rückfrage („again?“) überspringt das Original den nächsten
  Durchgang ganz. Longpath führt dessen Rufzeichen als Anrufer in der
  Liste; gezählt werden sie wie im Original nicht.
- Ein Rufzeichen wird je Zählung einmal gemeldet. Bleibt es zehn Minuten
  still (`POOL_S`), beginnt eine neue Zählung und damit eine neue Meldung.

## Prüfung

`tests/tst_rufzeichen_leser.cpp`: die Erwartungswerte der Tabellen
`kSaetze` (30 Sätze) und `kLaeufe` (6 Abläufe) sind die Ausgabe des
Originals (`python3`, `voice_spot.py` @ `561e1373e`) auf denselben
Eingaben, am 2026-12-02 erzeugt. Fällt ein Fall, weicht der Port ab.
