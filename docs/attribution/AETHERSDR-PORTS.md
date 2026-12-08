# AetherSDR whole-file ports

AetherSDR (https://github.com/aethersdr/AetherSDR) is GPLv3, as is
NereusSDR, so ported code carries forward under the same licence with
attribution per GPLv3 §5. Every file below has the project-level
AetherSDR copyright block in its own header; this table is the index.

Upstream reference: `../AetherSDR` at `3a1f59e`; the channel-strip
DSP below was taken later, at `31b29583`, and the Flex Stufe-1 wire
(discovery + command channel) later still, at `d58e2b8a`
(`v26.8.3-144-gd58e2b8a`).

The wider structural debt to AetherSDR (applet panel shape, style
palette, meter widgets, CtyDatParser, AdifParser) is catalogued in
`aethersdr-reconciliation.md` and `aethersdr-contributor-index.md`.
This file tracks *whole-file ports* added after that reconciliation.

| NereusSDR file | AetherSDR source | Rev | Ported | Notes |
|---|---|---|---|---|
| `src/core/CallsignInfo.h` | `src/core/CallsignInfo.h`, `src/core/CallsignUtils.h` | `3a1f59e` | 2026-08-07 | Namespace change. JSON cache round-trip and cty.dat prefix-fallback fields omitted — NereusSDR reads cty.dat through its own `CtyDatParser` and has no lookup cache. |
| `src/core/QrzClient.h` | `src/core/QrzClient.h` | `3a1f59e` | 2026-08-07 | Namespace change; log category localised. |
| `src/core/QrzClient.cpp` | `src/core/QrzClient.cpp` | `3a1f59e` | 2026-08-07 | Namespace change; `LogManager` category → local `Q_LOGGING_CATEGORY(lcQrz)`; user agent renamed; `nickname` field dropped with the struct field. |
| `src/core/strip/ClientPhaseRotator.h`, `.cpp` | `src/core/ClientPhaseRotator.{h,cpp}` | `31b29583` | 2026-08-08 | Namespace change; include paths rebased onto `core/strip/`. DSP unchanged. |
| `src/core/strip/ClientGate.h`, `.cpp` | `src/core/ClientGate.{h,cpp}` | `31b29583` | 2026-08-08 | As above. Downward expander / noise gate, first stage of the chain. |
| `src/core/strip/ClientEq.h`, `.cpp` | `src/core/ClientEq.{h,cpp}` | `31b29583` | 2026-08-08 | As above. |
| `src/core/strip/ClientDeEss.h`, `.cpp` | `src/core/ClientDeEss.{h,cpp}` | `31b29583` | 2026-08-08 | As above. |
| `src/core/strip/ClientComp.h`, `.cpp` | `src/core/ClientComp.{h,cpp}` | `31b29583` | 2026-08-08 | As above. |
| `src/core/strip/ClientTube.h`, `.cpp` | `src/core/ClientTube.{h,cpp}` | `31b29583` | 2026-08-08 | As above. |
| `src/core/strip/ClientPudu.h`, `.cpp` | `src/core/ClientPudu.{h,cpp}` | `31b29583` | 2026-08-08 | As above. This is the AetherVoice exciter. |
| `src/core/strip/ClientReverb.h`, `.cpp` | `src/core/ClientReverb.{h,cpp}` | `31b29583` | 2026-08-08 | As above. No `setEnabled()` upstream; wet mix at zero is its bypass. |
| `src/core/strip/ClientFinalLimiter.h`, `.cpp` | `src/core/ClientFinalLimiter.{h,cpp}` | `31b29583` | 2026-08-08 | As above. No `setEnabled()` upstream — a brickwall that can be switched off is not one. |
| `src/core/SignalHistoryStore.h`, `.cpp` | `src/gui/MainWindow.{h,cpp}` — `SHistoryEntry` (`MainWindow.h:1023-1046`), `rebuildSHistoryForPan` (`:9568-9676`), `expireSHistoryMarkers` (`:9732-9755`), hit-merge from `onSpectrumReadyForSHistory` (`:9830-9877`) | `0cd4559` | 2026-08-19 | Extracted from `MainWindow` into a standalone, clock-injected class — upstream calls `QDateTime::currentMSecsSinceEpoch()` mid-computation, which makes the 2-minute voice→QRM rule untestable. All time constants and thresholds unchanged. Four documented deviations in the header: own class; no `carrierScore` (the CNN branch is dead upstream too — no model ships); one entry list instead of `QHash<panId, …>` (single pan until 3F); thresholds as fields instead of mid-computation `AppSettings` reads. Parameter renamed `signals` → `detections`: `signals` is a Qt macro for `public`. |
| `src/core/VoiceSignalDetector.h`, `.cpp` | `src/core/VoiceSignalDetector.{h,cpp}` | `0cd4559` | 2026-08-19 | Namespace change; `LogManager.h` → local `Q_LOGGING_CATEGORY(lcSHistory)`. Detection logic, thresholds and comments unchanged. The companion `SignalClassifier` (ONNX) is deliberately **not** ported: the detector never calls it, and upstream ships no `.onnx` model — see the header for the measurement. Upstream comment error preserved verbatim with a note beside it (`sLabel` example says `-85 → "S8"`; the scale and the code both give S7). |
| `src/core/SpeProtocol.h`, `.cpp` | `src/core/SpeProtocol.{h,cpp}` | `d58e2b8a` | 2026-10-09 | Namensraum `AetherSDR` → `Longpath`; Einbindepfad auf `core/`; Hausstil-Klammern um die einzeiligen `if`-Zweige (Longpath-Stilregel „Braces on all control flow"). Rahmung, Pruefsummen, Zustandsdekodierung, Tabellen (Baender, Warnungen, Alarme, Geraete) und RFC-2217-Rahmen unveraendert, Kommentare uebernommen. Das PROTOKOLL selbst stammt nicht von AetherSDR, sondern aus SPEs eigener „Application Programmer's Guide" Rev 1.1 (2015-10-15); AetherSDR hat es gelesen und in diese Form gebracht, und diese Form ist das Portierte — **Longpath hat das Dokument selbst nicht gesehen**: am 2026-10-09 gesucht und oeffentlich nicht auffindbar (SPE gibt es offenbar nur direkt heraus), womit auch die Byte-Folgen und Tabellen zweite Hand sind. AetherSDRs an einem echten 1.5K-FA gemessene Angaben (Balkenschwellen 450/500/600 usw., abschliessendes CR LF noetig) sind uebernommen und im Kopf als uebernommen gekennzeichnet — Longpath hat kein SPE am Kabel. |
| `tests/tst_spe_protokoll.cpp` | `tests/spe_protocol_test.cpp` | `d58e2b8a` | 2026-10-09 | Form umgestellt: AetherSDR zaehlt in einem nackten `main()`, Longpath nimmt QTest mit deutschen Fallnamen. Geprueffaelle und erwartete Werte dieselben, einschliesslich des woertlichen 67-Zeichen-Beispiels aus §5 der Herstelleranleitung. Drei Faelle sind eigen: zwanzig Rahmen in einem Stueck, derselbe Rahmen Byte fuer Byte gefuettert, und eine Telnet-Aushandlung mitten im Strom. |
| `src/core/SpeConnection.h`, `.cpp` | `src/core/SpeConnection.{h,cpp}` | `d58e2b8a` | 2026-10-09 | Namensraum `AetherSDR` → `Longpath`; Einbindepfad auf `core/`; `LogManager.h` → eigene Kategorie `Q_LOGGING_CATEGORY(lcSpe, "longpath.spe")` nach dem Muster von `PgxlConnection.cpp:25` (AetherSDR schreibt in `lcTuner`, das es hier nicht gibt). **Ein echter Fehler behoben, nicht uebernommen:** das Vorbild hat keinen Destruktor, und weil `m_socket` VOR den drei Zeitgebern erklaert ist, ruft `~QTcpSocket` ueber `disconnected()` noch in `onTransportDown()` und damit in schon abgebaute Zeitgeber — sichtbar nur als die irrefuehrende Warnung „Timers cannot be started from another thread". `tst_spe_verbindung::keinRueckrufAusDemAbbau` nagelt es fest. Dazu vier Griffe fuer den Pruefstand, die beim Vorbild `static constexpr` bzw. im Konstruktor festverdrahtet sind (`setPollIntervalMs`, `setSilentPollLimit`, `setPowerOnPulseScale`, `setReconnectIntervalMs`) und ein zusaetzliches Signal `powerOnPulseFinished` — ohne beides ist ohne Geraet nichts pruefbar. Transport, Taktlogik, Stilleerkennung, Impulsfolge und Kommentare sonst unveraendert. |
| `tests/tst_spe_verbindung.cpp` | — (Longpath-eigen) | — | 2026-10-09 | Kein Port: AetherSDR hat fuer `SpeConnection` keinen Pruefstand. Ein eigener `QTcpServer` auf 127.0.0.1 spricht die Rahmen des Verstaerkers nach, 14 Faelle. In der Tabelle gefuehrt, weil er zum Port gehoert und erklaert, warum die vier Griffe oben existieren. |
| `src/gui/applets/SpeApplet.h`, `.cpp` | `src/gui/SpeApplet.{h,cpp}` | `d58e2b8a` | 2026-10-09 | Was das Feld ANZEIGT und was bewusst nicht (keine Bandtasten, kein Menuelauf, kein Hand-Abstimmen des ATU) ist uebernommen; WIE es aussieht, folgt dem Haus. Erbt `AppletWidget` statt `QWidget`; Longpaths `HGauge`-Setter statt AetherSDRs Konstruktor mit Stellungen (`setBallistics`, `clearPeak`, `setValueImmediate` gibt es hier nicht); die drei Messwerte stehen ueber `setReadout` in der Mulde statt in eigenen Beschriftungsfeldern, womit drei QLabel und ihre 10-Hz-Bremse entfallen; `Style::themed()` + StyleConstants.h statt `ThemeManager` mit `{{color.*}}`-Vorlagen, mit den OPERATE/STANDBY-Farben WOERTLICH aus `Rf2ksApplet::setOperateMode` (keine neue Farbe, keine neue Schriftstufe); `markTxKeying()` entfaellt (kein Gegenstueck) und steht stattdessen im Sprechblasentext; eigener `Pill`-enum statt der geteilten `AmpPillState`-Kopfdatei. Eine Abweichung in der Sache: `setFaultText` nimmt zusaetzlich `alarm` und faerbt eine WARNUNG bernstein, nur einen ALARM in der Gefahrenfarbe — AetherSDR nimmt fuer beides die Gefahrenfarbe, und der Hausstil haelt das kraeftige Rot der Gefahr vor. Dazu sechs Lesezugriffe fuer den Pruefstand. Verhalten, Knopfumfang und die Begruendungen in den Kommentaren unveraendert — einschliesslich der Entscheidung, bei STILLE alle Messwerte zu leeren. |
| `src/gui/setup/SpePage.{h,cpp}`, `tests/tst_spe_anbindung.cpp` | — (Longpath-eigen) | — | 2026-10-09 | Kein Port. AetherSDR haengt den SPE als eine ZEILE in einen gemeinsamen Peripherals-Tab; Longpath hat je Zubehoer eine eigene Einstellseite (RfKitPage, FourO3APage), und dieser Form folgt SpePage. Der Pruefstand haengt Treiber und Feld ans ECHTE MainWindow und sucht das Applet darin, statt es selbst zusammenzustecken — sonst pruefte er seine eigene Verdrahtung und nicht die der Anwendung. |
| `src/core/AcomProtocol.h`, `.cpp` | `src/core/AcomProtocol.{h,cpp}` | `d58e2b8a` | 2026-10-09 | ACOM S-Serie (500S/600S/700S/1200S/1400S/2020S). Namensraum `AetherSDR` → `Longpath`; Einbindepfad auf `core/`; Hausstil-Klammern um die einzeiligen `if`-Zweige. Rahmung, Pruefsumme, Telemetrie-Dekodierung, Band-/Fehler-/Geraetetabelle und die Selbstskalierung (`tierForForwardPower`) unveraendert, Kommentare uebernommen. **Die beste Herkunft der vier Verstaerker:** das Protokoll stammt aus der veroeffentlichten Beschreibung des Herstellers selbst („RF Amplifier ACOM 600S Serial Port Communication Protocol" v1.1, 2014-12-04), und AetherSDR hat den Treiber GEGEN EIN ECHTES 600S gefahren — hardwarebestaetigt sind dessen Balkenschwellen (600/700 W) und die Wortfolge des Betriebsstundenzaehlers. Die Zahlen der uebrigen fuenf Modelle sind abgeleitet und im Quelltext als abgeleitet gekennzeichnet; namentlich ist der Modellname NICHT die Nennleistung (1200S kann 1000 W, 2020S 1500 W). Longpath hat weder die Beschreibung noch ein Geraet gesehen. |
| `tests/tst_acom_protokoll.cpp` | `tests/acom_protocol_test.cpp` | `d58e2b8a` | 2026-10-09 | Form umgestellt (nacktes `main()` → QTest, deutsche Fallnamen). Geprueffaelle und erwartete Werte dieselben, einschliesslich der fuenf in der Herstellerbeschreibung ABGEDRUCKTEN Pruefsummen. Vier Faelle sind eigen: Rahmen Byte fuer Byte gefuettert, zwanzig Rahmen am Stueck (der ACOM schiebt von selbst), die Stufenfolge wirklich aufsteigend, und die Phantom-Rahmen `55 AB 02` / `55 A8 03` — die beiden einzigen Byte-Folgen, die ohne die Laengen-Untergrenze als gueltiger Rahmen durchgingen (durchgezaehlt, nicht geraten). AetherSDRs eigener Laengen-Fall prueft den 72-Byte-Deckel nicht (sein Laengenbyte ist 0x00, nicht 0xFF wie sein Kommentar sagt) — hier richtiggestellt. |
| `src/core/AcomConnection.h`, `.cpp` | `src/core/AcomConnection.{h,cpp}` | `d58e2b8a` | 2026-10-09 | Namensraum `AetherSDR` → `Longpath`; Einbindepfad auf `core/`; `LogManager.h` → eigene Kategorie `lcAcom`. **Ein Destruktor ergaenzt** — beim Vorbild fehlt er, und es ist dieselbe Falle wie bei `SpeConnection` (`m_socket` vor den drei Zeitgebern erklaert, `~QTcpSocket` loest `disconnected()` aus, `onTransportDown()` greift nach schon zerstoerten Zeitgebern); bei SpeConnection ist sie unter AddressSanitizer als heap-use-after-free belegt. Dazu drei Griffe fuer den Pruefstand (`setKeepaliveIntervalMs`, `setSystemConfigRetryMs`, `setReconnectIntervalMs`) und ein lesender Zaehler — ohne sie dauerte der Fall „fuenfmal versucht, dann aufgegeben" allein vier Sekunden. Transport, Wachtakt, Selbstskalierung samt Entprellung, die 0x86-Quittung NUR fuer die angefragte 0x11 und die Kommentare unveraendert. |
| `tests/tst_acom_verbindung.cpp` | — (Longpath-eigen) | — | 2026-10-09 | Kein Port: AetherSDR hat fuer `AcomConnection` keinen Pruefstand. Der Kunstverstaerker SCHIEBT von selbst (anders als die von SPE und KPA500, die nur antworten) und kann das Einschalten „vergessen", ohne dass der Wirt es erfaehrt — nur so ist der Wachtakt pruefbar, und nur so faellt auf, dass die geschobenen Rahmen NICHT quittiert werden (21 Quittungen bei 20 Rahmen, wenn man es falsch macht). 11 Faelle. |
| `src/gui/applets/AcomApplet.h`, `.cpp` | `src/gui/AcomApplet.{h,cpp}` | `d58e2b8a` | 2026-10-09 | Was das Feld ANZEIGT und was bewusst nicht (drei Balken ohne Umschalter, der Drainstrom als Zahl, drei eigene Zustandsknoepfe statt eines Umschalters) ist uebernommen; WIE es aussieht, folgt dem Haus. Erbt `AppletWidget` statt `QWidget`; Longpaths `HGauge`-Setter mit `setReadout()` in der Mulde statt eigener Beschriftungsfelder; `Style::themed()` + StyleConstants.h statt `ThemeManager`, Knopffarben die benannten `kAmpOperateActiveBtnStyle`/`kAmpNeutralBtnStyle` (keine neue Farbe, keine neue Schriftstufe); eigener Pill-enum. Dazu zehn Lesezugriffe fuer den Pruefstand — darunter die beiden Balkenachsen, ohne die sich nicht belegen laesst, dass BEIDE mit der Modellstufe nachgezogen werden. |
| `src/gui/setup/AcomPage.{h,cpp}`, `tests/tst_acom_anbindung.cpp` | — (Longpath-eigen) | — | 2026-10-09 | Kein Port. Die Einstellseite folgt SpePage/Kpa500Page; sie hat zwei Felder WENIGER als die des KPA500, beide aus einem Grund: die Datenrate ist fest 9600 8N1 (vom Hersteller vorgeschrieben), und es gibt keinen Modellwaehler, weil die Beschreibung nur einen Typcode dokumentiert und die Stufe aus der beobachteten Leistung geschlossen wird. Der Pruefstand haengt Treiber und Feld ans ECHTE MainWindow. |

## Why the upstream issue numbers stay in the comments

`#3990` (session-retry flag leak; latitude accepted without longitude)
and `#4043` (`<QRZDatabase>` root element swallowing `<Session>`) refer
to AetherSDR's tracker, not ours. They are kept because they document
failures that are silent until they bite: a half-coordinate pair puts
every European station in the Gulf of Guinea, and the root-element bug
broke login end-to-end with no visible error. `tests/tst_qrz_client.cpp`
pins both.

## Not ported

AetherSDR keeps QRZ passwords in the OS keychain via QtKeychain.
NereusSDR has no such dependency, so `src/core/CredentialStore.{h,cpp}`
is NereusSDR-original: macOS login keychain through the `security` CLI,
session-memory everywhere else, with `isPersistent()` so the UI can say
which of the two it got.

## A proprietary SDR client — design inspiration, no code and no data

The channel strip's equaliser picture was shown a proprietary SDR
client's CFC editor as a reference: numbered knots, two curves on one
plot with a legend, a numeric table under the graph, named preset buttons, a filled area under
the curve. Those patterns influenced the layout here.

That client is not open source and its licence is unknown to this project.
So the line drawn is:

**Taken:** the shape of the interaction. Numbering the knots, putting
the numbers under the picture, naming the presets, drawing the target as
a second dashed curve. Layout conventions are not anybody's property and
several of these predate both programs by decades in studio equipment.

**Not taken:** any code, and any data. In particular the CFC preset
values visible in the reference screenshots — FLAT / VOICE / STUDIO /
ESSB / DX, each with ten frequency, compression and post-gain figures —
were NOT copied. Somebody chose those numbers and that is their work.

Every curve in `src/core/strip/StripTargets.cpp` is this project's own,
derived from the transmit bandwidth each profile is for and from what a
speech spectrum needs to survive it. They are opinions, they are
labelled as opinions in the code, and they can be argued with on their
own terms — which would be impossible if their real origin were an
undocumented copy.

This note exists because the alternative is somebody finding those
curves in two years, noticing the resemblance to a screenshot in the
issue tracker, and having no way to tell whether the project has a
licensing problem. It does not.

## Channel-strip stage graphics — behaviour taken from AetherSDR

`src/gui/applets/StripGraphics.cpp`, 2026-08-09. No code copied; these
widgets are NereusSDR-original and are written against NereusSDR's own
style tokens. What was taken is a set of decisions, from AetherSDR's
`src/gui/ClientCompCurveWidget.cpp` and `ClientGateCurveWidget.cpp` at
`31b29583`, after the bench reported that our first attempt was hard to
read and named AetherSDR as the thing that gets it right.

Read, and adopted:

  - **The ball is a one-pole smoother, not a peak hold.** Alpha 0.30 per
    tick on the widget's own 33 ms timer. AetherSDR's comment gives the
    reason — it "keeps the ball from twitching on silent frames where
    the peak meter reads -120 dBFS". Our first version used peak hold
    with decay, copied from our own level bars, which is right for a bar
    and wrong for a ball: it snaps up on every syllable.
  - **A 30 Hz timer per widget** rather than the window's 10 Hz meter
    tick. At 10 Hz a gliding ball is visibly stepped.
  - **A radial-gradient glow with a white core**, so the ball reads as a
    light source and stays findable over an amber threshold line.
  - **Labelled major ticks on BOTH axes**, minors between, unity dashed.
    We had deliberately left the axes bare; that was the main reason the
    picture was hard to read.
  - **The gate's deadband as a shaded band**, not two lines. The
    operator's question is whether the ball is inside the sticky zone,
    and a region answers it by containing the ball.
  - **A tick range of -80 dB for the gate** and -60 for the others,
    because a gate attenuates below where a compressor ever goes.
  - **Amber for the gate, cyan for the rest**, so the colour says what
    kind of stage it is before the title is read.

Constants that are AetherSDR's judgement rather than arithmetic — the
0.30 smoothing alpha, the 33 ms interval, the 12 dB tick spacing — are
noted as theirs at the point of use in `StripGraphics.h`.

## The equaliser's user interface — whole-file ports

Requested at the bench: "copy AetherSDR's EQ, functions and display,
1:1". `core/strip/ClientEq` was already a verbatim port of the same
upstream, so this reunites the DSP with the interface written for it.

| NereusSDR file | AetherSDR source | Rev | Ported | Notes |
|---|---|---|---|---|
| `src/gui/applets/eq/ClientEqCurveWidget.h`, `.cpp` | `src/gui/ClientEqCurveWidget.{h,cpp}` | `31b29583` | 2026-08-09, repainted 2026-08-11 | Namespace change; includes rebased. **All** colours now come from EqPalette.h — see below. Behaviour unchanged. |
| `src/gui/applets/eq/ClientEqFftAnalyzer.h`, `.cpp` | `src/gui/ClientEqFftAnalyzer.{h,cpp}` | `31b29583` | 2026-08-09 | Namespace change only. Takes `update(samples, count)`, so NereusSDR's `MicSpectrum` can feed it unchanged. |
| `src/gui/applets/eq/ClientEqEditorCanvas.h`, `.cpp` | `src/gui/ClientEqEditorCanvas.{h,cpp}` | `31b29583` | 2026-08-09 | Namespace change; includes rebased. |
| `src/gui/applets/eq/ClientEqParamRow.h`, `.cpp` | `src/gui/ClientEqParamRow.{h,cpp}` | `31b29583` | 2026-08-09 | As above. |
| `src/gui/applets/eq/ClientEqIconRow.h`, `.cpp` | `src/gui/ClientEqIconRow.{h,cpp}` | `31b29583` | 2026-08-09 | As above. |
| `src/gui/applets/eq/ClientEqOutputFader.h`, `.cpp` | `src/gui/ClientEqOutputFader.{h,cpp}` | `31b29583` | 2026-08-09 | Namespace change; includes rebased. |
| `src/gui/applets/eq/StripEqPanel.h`, `.cpp` | `src/gui/StripEqPanel.{h,cpp}` | `31b29583` | 2026-08-09, extended 2026-08-11 | Namespace change; includes rebased; talks to `EqHost` instead of AetherSDR's `AudioEngine`. 2026-08-11: NereusSDR-original Undo/Redo buttons + Ctrl+Z / Ctrl+Shift+Z window-scoped shortcuts added (backed by `EqHistory`/`EqHost`, both NereusSDR-original); three copies of the row-button stylesheet folded into `kRowButtonStyle`. |
| `src/core/ClientPuduMonitor.h`, `.cpp` | `src/core/ClientPuduMonitor.{h,cpp}` | `31b29583` | 2026-08-11 | The record-then-listen monitor, ported whole at the bench's request ("copy everything from Aether, A to Z"). Namespace change; includes rebased. Three named divergences, each forced by a missing AetherSDR subsystem: format ladder spelled out locally (no `AudioDeviceNegotiator`), `qCInfo/qCWarning(lcAudio)` instead of `AudioSummaryLogger`, `setOutputDevice` kept but unrouted (no `AudioOutputRouter`). Capture format unchanged (int16 stereo 24 kHz); MainWindow's feed lambda converts NereusSDR's float-mono-48k post-strip tap. Wiring in `MainWindow::wirePuduMonitor` mirrors upstream's MainWindow structure: strip-hosted buttons, `muteRxRequested` RX gate, auto-play on `recordingStopped`. |

### Colours: kept as NereusSDR's, which cost almost nothing

The bench asked for AetherSDR's functions with NereusSDR's colours. That
turned out to be nearly free, and the reason is worth recording: **seven
of the nine colours these widgets paint with are byte-identical to
NereusSDR's own style tokens**, because NereusSDR's palette descends
from AetherSDR in the first place — see `aethersdr-reconciliation.md`,
which lists the style palette among the structural debt.

  #0a0a18 → kPanelBg        #00b4d8 → kAccent
  #203040 → kButtonHover    #0f0f1a → kAppBg
  #405060 → kTextInactive   #1a2a38 → kTitleGradBot
  #304050 → kOverlayBorder  #0070c0 → kBlueBg

Those are now written as the tokens in painting code, so they follow
NereusSDR if it ever repaints. Inside Qt stylesheet strings they are
left as literals: substituting there means `.arg()` formatting through a
verbatim port, which is churn for no visual difference, since the values
already agree.

**Superseded 2026-08-11 — every colour is now NereusSDR's.**

The paragraph above used to say that six literals had no NereusSDR
equivalent and were left alone, on the reasoning that a colour chosen to
sit between two others stops working when snapped to one of them. Sound
reasoning; it did not survive the instruction that the equaliser is to
look like the rest of the program and nothing else.

Every colour in `src/gui/applets/eq/` now comes from
`src/gui/applets/eq/EqPalette.h`, which is **one table** mapping
AetherSDR's palette onto NereusSDR style tokens. The borrowed files
reference names from that table; none of them contains a hex literal.

That is deliberate and it is the same device as EqHost: a re-sync
against upstream re-applies one substitution rather than reconstructing
a hundred separate decisions. The port is no longer byte-identical to
`31b29583`, but the difference is mechanical and reviewable in a single
header.

**Three new colours.** The eight-hue band palette is functional — it is
how one band is told from another when several overlap, and it could not
be dropped. NereusSDR had four accents to spend on it, so a coral, a
blue and a violet were added to `StyleConstants.h` as
`kEqBand0`..`kEqBand7`, spaced to stay apart on #0a0a18.

**One behavioural change, and it is not AetherSDR's.** The default band
layout is NereusSDR's own — see `src/core/strip/EqBandLayout.h`.
`ClientEq::defaultBand()` is untouched; the panel and the presets call
the NereusSDR table instead, which adds seven spare shaping handles at
unity gain and switched off. AetherSDR's DSP is unaffected and the three
presets sound exactly as they did.
| `src/gui/FramelessMoveHelper.h` | `src/gui/FramelessMoveHelper.h` | `31b29583` | 2026-08-20 | Nur Namensraum geaendert. Fenster an der Titelleiste ziehen; auf macOS bewusst OHNE startSystemMove (manuell mit grabMouse). |
| `src/gui/FramelessResizer.{h,cpp}` | `src/gui/FramelessResizer.{h,cpp}` | `31b29583` | 2026-08-20 | Nur Namensraum geaendert. Groessenaenderung an allen Kanten und Ecken eines rahmenlosen Fensters, Filter auf dem QWindow statt im Widgetbaum. |
| `src/gui/FloatingContainerWindow.{h,cpp}` | `src/gui/WindowChrome.{h,cpp}` | `31b29583` | 2026-08-20 | Strukturell nachgebaut, nicht uebersetzt: eigene Titelleiste als Ziehgriff plus sichtbarer Anfasser unten rechts. Longpath-eigene Zutaten: der gelbe Streifen links (nach der Vorlage), der Andock-Knopf, und WA_NativeWindow auf dem Anfasser (macOS-Notwendigkeit wegen des nativen QRhi-Panadapters). |

## 3D stacked-trace spectrum surface ("3DSS")

AetherSDR v26.7.1 added a perspective stacked-trace display mode
("3DSS") as a toggle on its existing `SpectrumWidget`, not a separate
widget: a rolling history of FFT rows drawn back-to-front as a
receding trapezoid, height anchored to the noise floor. AetherSDR
ships both a GPU height-map mesh path (dedicated shaders, a static
~1.47M-vertex buffer, ring-buffered height texture) and a CPU QImage
fallback for when the mesh cannot be created. Longpath's first port
takes only the CPU path — see `src/gui/DssRenderer.h` for the full
rationale (no new shader/pipeline needed; the CPU surface composites
through the existing overlay textured-quad pipeline) and what was
deliberately left out (GPU mesh, native-tile "supplemental" overhang
channels — Longpath has no native-tile waterfall source — reprojection
on pan/zoom, deep scrollback history).

| NereusSDR file | AetherSDR source | Rev | Ported | Notes |
|---|---|---|---|---|
| `src/gui/DssRenderer.h`, `.cpp` | `src/gui/DssRenderer.{h,cpp}` | `31b29583` | 2026-09-03 | Reduced-scope CPU-only port: ring buffer + `pushRow` (resample, median-of-3, temporal blend) + `image()` and the geometry/colour passes of `rebuild()` carried over close to verbatim, including the shared geometry constants. `rebuild()`'s drawing pass is Longpath-original (2026-09-03): AetherSDR's QPainter painter's-algorithm surface (767 trapezoids + 767 AA lines per trace, back to front) measured 0.6–1.3 s per frame on an Apple-silicon MacBook Air; replaced by a front-to-back horizon rasteriser with the pen width reproduced as coverage — equivalent picture, 7–10 ms. GPU mesh accessors, `pushRowWithSupplemental`, `reprojectFrequencyFrame`, deep history scrollback, and `dssDepthVisibleSegments` omitted — see the file header. `SpectrumWidget` integration (`SpectrumRenderMode`, the "Spectrum: 2D / 3D" combo in `SpectrumOverlayPanel`'s Display flyout, the GPU-texture upload of the rendered QImage through the existing overlay pipeline) is Longpath-original, not a port: AetherSDR wires its GPU mesh path through `dss_mesh.vert`/`.frag` (not ported) and a "3D VIEW" menu section with Floor/Gain/Span sliders (not yet ported — Longpath's v1 uses AetherSDR's own defaults, floor offset −6 dB and zCurve 0.70, in place of dedicated controls). |
| `src/core/DevAutomationServer.h`, `.cpp` | `src/core/AutomationServer.{h,cpp}`, `docs/automation-bridge.md` | `d58e2b8a` | 2026-09-06 | Structural derivative, not a line-by-line port -- AetherSDR's file is ~12,000 lines across four phases and 25 verbs; this is a from-scratch, much smaller Phase 0 (read-only: `dumpTree` + `grab`), written for Longpath's own widget vocabulary. Carried over: the opt-in env-var gate (off unless `LONGPATH_AUTOMATION` is set), the `QLocalServer` line/JSON protocol shape, the per-widget JSON fields (class, objectName, accessibleName, enabled, visible, geometry, checked/text for checkable buttons, range for sliders/spinboxes, combo items, a generic best-effort `value`), and -- the one piece that is a direct, load-bearing technique, not just a shape -- `QRhiWidget::grabFramebuffer()` for GPU-widget capture (a real Qt 6.7+ API; AetherSDR's own comment pointed at exactly this call, `w->grab()` alone returns an empty image for a `QRhiWidget`). Target resolution widened same-day (2026-09-06) to fall back from objectName to a namespace-stripped class-name match, after dogfooding found the live panadapter carries no objectName of its own -- AetherSDR's own `resolveWidget()` documents the identical fallback for the identical reason. Everything else in AetherSDR's file (interact/drive verbs, live model reads, TX-safety gating, multi-instance identity, the MCP wrapper) is out of scope for this file -- see `docs/architecture/2026-09-06-dev-automation-bridge-design.md` for the phased plan. |
| `src/core/RttyDecoder.h`, `.cpp` | `src/core/RttyDecoder.{h,cpp}` | `d58e2b8a` | 2026-09-06 | Near-verbatim port of AetherSDR's native RTTY (Baudot/ITA2) decoder -- no Thetis equivalent exists at all, so this is sole-source like the automation bridge above. Carried over close to verbatim: mark/space biquad bandpass design, envelope-based Schmitt-trigger bit slicing, proportional (25%-per-edge) clock recovery, the 5-bit shift-register/LTRS-FIGS state machine, and the Baudot/ITA2 character tables (the international standard, not AetherSDR-original). Sample rate re-derived for Longpath's native 48 kHz WDSP RX output instead of AetherSDR's 24 kHz (the biquad design already parameterizes on sample rate, so this needed no resampler). Default mark/shift deliberately NOT copied from AetherSDR's own numeric defaults (2125/170 Hz) -- reads the already-existing, Thetis-sourced `SliceModel::rttyMarkHz`/`rttyShiftHz` (2295/170 Hz, `setup.designer.cs:40635-40665 [v2.10.3.13]`) instead, since that's the value the operator already tunes via `RxApplet`'s `RttyMarkShiftContainer`. `feedAudio()`'s signature changed to a raw `(const float*, int frames)` pointer/count pair instead of AetherSDR's `QByteArray`, to match Longpath's `AudioTapRing::read()` shape. Verified end-to-end (not just eyeballed) against a synthetic AFSK signal in `tests/tst_rtty_decoder.cpp`. |
| `src/gui/RttyDecoderSensitivity.h` | `src/gui/RttyDecoderSensitivity.h` | `d58e2b8a` | 2026-09-06 | Near-verbatim port: identical slider-to-confidence-threshold formula (0..100 -> 0.50..0.95) and rationale. Namespace only. |
| `src/gui/applets/RttyDecoderApplet.h`, `.cpp` | `src/gui/PanadapterApplet.cpp` (RTTY control set) | `d58e2b8a` | 2026-09-06 | Structural derivative, not a port -- Longpath has no `PanadapterApplet` equivalent, so the widget tree is new code against Longpath's own `AppletWidget` base class. The control SET (decoded-text output, mark/space level meters via `HGauge`, a lock/SNR status capsule, baud-rate/reverse-polarity/sensitivity controls) mirrors AetherSDR's RTTY panel. Mark/Shift are shown read-only here rather than duplicated as editable controls, since `RxApplet`'s existing `RttyMarkShiftContainer` already edits the same Thetis-sourced `SliceModel` fields -- this applet just reads them live. Visibility gate (`DSPMode::DIGL` only, "RTTY is a DIGL submode") is Longpath-native, matching the already-documented rule in `RxApplet::applyModeVisibility`, not an AetherSDR behavior. |
| `src/core/CwDecoder.h`, `.cpp` | `src/core/CwDecoder.{h,cpp}` | `e944ec49` | 2026-09-21 | Structural and behavioral derivative of AetherSDR's ggmorse wrapper (the state after `6e58e633`, "Fix CW decoder parameter races"): worker thread, one coherent pending-parameter snapshot, mono ring drained one ggmorse frame per call, lock semantics, queued-at-delivery statistics. Translated for Longpath's audio-tap convention (48 kHz interleaved float32 in, mono float32 to ggmorse -- AetherSDR downmixes 24 kHz stereo to int16). `setKnownParameters` (TX-side decoder) and the speed range (an AetherSDR patch to ggmorse, not vendored here) are not carried over. ggmorse itself is vendored pristine (MIT): `GGMORSE-PROVENANCE.md`. |
| `src/gui/applets/CwDecoderApplet.h`, `.cpp` | `src/gui/PanadapterApplet.cpp` (CW decode control set) | `e944ec49` | 2026-09-21 | Structural derivative, not a port: the control set (decoded text, pitch/speed readout, lock-pitch / lock-speed toggles, Clear) against Longpath's own `AppletWidget`, the same shape as `RttyDecoderApplet`. Pitch band = the operator's CW pitch (AppSettings `CWPitch`, Thetis-sourced) +/- 150 Hz, after AetherSDR's `setKnownParameters` padding; since 2026-09-27 it follows `RadioModel::cwPitchChanged` live. Mode gate `DSPMode::CWL`/`CWU` in MainWindow, the RTTY applet's pattern. |
| `src/core/cw/IambicKeyer.h`, `.cpp` | `src/core/IambicKeyer.{h,cpp}` | `d58e2b8a` | 2026-11-17 | Whole-file port of the software iambic keyer (modes A and B, dedicated worker thread, absolute-grid element scheduling of AetherSDR #4823, scheduled-instant callback of #4890/#4942). Namespace change; the `ThreadName.h` include and its one call (`setCurrentThreadName`) dropped. Logic, constants and comments unchanged. Driven by `src/core/midi/MidiKeyInput` (HaliKey MIDI) through `src/core/cw/CwTastung`. |

The rows below close a 2026-09-08 compliance-sweep gap: the first real
full-tree CI run against this branch (`CHECK_NEW_PORTS_FULL=1
scripts/check-new-ports.py`, added 2026-05-13, never actually executed
for this branch before its first pull request) found that every KiwiSDR
file, the ASR backend, and a handful of others already carry a complete
`// Ported from AetherSDR <path> [@31b29583]` header — they were simply
never given a row here. No header content changed; this is registration
only.

| `src/core/KiwiSdrClient.h`, `.cpp` | `src/core/KiwiSdrClient.{h,cpp}` | `31b29583` | 2026-08-23 | KiwiSDR client connection (Stufe 2). Namespace change, include paths rebased; KiwiSDR wire protocol itself credited to John Seamons (ZL/KF6VO), kiwisdr.com. 2026-09-21 [@6701ffbc, @4a70e2b4] (#5536/#5655): waterfall start scale from the server's `zoom_max` (`m_waterfallZoomMax`), `zoom_cap` only as the request ceiling (`effectiveWaterfallZoomCap()`); the local 2^24 helpers moved to KiwiSdrProtocol. |
| `src/core/KiwiSdrManager.h`, `.cpp` | `src/core/KiwiSdrManager.{h,cpp}` | `31b29583` | 2026-08-23 | Namespace change only. |
| `src/core/KiwiSdrProtocol.h`, `.cpp` | `src/core/KiwiSdrProtocol.{h,cpp}` | `31b29583` | 2026-08-23 | Namespace change only. 2026-09-21 [@6701ffbc]: `waterfallStartFixedPointScale` / `waterfallStartFixedPoint` / `waterfallStartFixedPointToLowMhz` -- the scale is `1024 << zoom_max`, not a constant. |
| `src/core/KiwiSdrClient.h`, `.cpp` | `src/core/KiwiSdrClient.{h,cpp}` | `31b29583` | 2026-08-23 | KiwiSDR client connection (Stufe 2). Namespace change, include paths rebased; KiwiSDR wire protocol itself credited to John Seamons (ZL/KF6VO), kiwisdr.com. |
| `src/core/KiwiSdrManager.h`, `.cpp` | `src/core/KiwiSdrManager.{h,cpp}` | `31b29583` | 2026-08-23 | Namespace change only. 2026-09-21 (Longpath): signal `sliceTrackingUpdated` emitted from `assignSliceToProfile` / `updateSliceTracking` -- the observable edge for the tracking test; no upstream equivalent. |
| `src/core/KiwiSdrProtocol.h`, `.cpp` | `src/core/KiwiSdrProtocol.{h,cpp}` | `31b29583` | 2026-08-23 | Namespace change only. 2026-09-21 (Longpath): `carrierSymmetricCwPassband` -- Longpath's CW filters are pitch-centred (Thetis), upstream's are carrier-symmetric (Flex); takes the pitch back out before `formatSoundTuneCommand` adds it. No upstream equivalent. |
| `src/core/KiwiSdrCredentialStore.h`, `.cpp` | `src/core/KiwiSdrCredentialStore.{h,cpp}` | `31b29583` | 2026-08-23 | Namespace change only. |
| `src/core/KiwiSdrRedirectPolicy.h`, `.cpp` | `src/core/KiwiSdrRedirectPolicy.{h,cpp}` | `31b29583` | 2026-08-23 | Namespace change only. |
| `src/core/KiwiSdrTxMutePolicy.h` | `src/core/KiwiSdrTxMutePolicy.h` | `31b29583` | 2026-08-23 | Namespace change only. |
| `src/core/KiwiPublicDirectory.h`, `.cpp` | `src/core/KiwiPublicDirectory.{h,cpp}` | `31b29583` | 2026-08-27 | `ext_api`-aware public receiver directory client. Namespace change only. |
| `src/core/ReceivePresentationSync.h`, `.cpp` | `src/core/ReceivePresentationSync.{h,cpp}` | `31b29583` | 2026-08-27 | Namespace change only. |
| `src/core/WaterfallRate.h` | `src/core/WaterfallRate.h` | `31b29583` | 2026-08-27 | Namespace change only. |
| `src/gui/KiwiPublicReceiverPicker.h`, `.cpp` | `src/gui/KiwiPublicReceiverPicker.{h,cpp}` | `31b29583` | 2026-08-27 | Public-directory picker dialog. Namespace change only. |
| `src/gui/KiwiRebindTracker.h` | `src/gui/KiwiRebindTracker.h` | `31b29583` | 2026-08-27 | Namespace change only. |
| `src/gui/KiwiSdrTraceMath.h` | `src/gui/KiwiSdrTraceMath.h` | `31b29583` | 2026-08-27 | Namespace change only. |
| `src/gui/MainWindow_KiwiSdr.cpp` | `src/gui/MainWindow_KiwiSdr.cpp` | `31b29583` | 2026-08-23 | Stufe 4 (Bedienflaeche). Upstream is ~2429 lines across ~30 `MainWindow` methods; most depend on features Longpath doesn't have yet (per-slice virtual antennas, band recall, diversity — Stufe 7, deliberately deferred). This file ports the bridge that does exist: manager state → applet display, audio + waterfall wiring. 2026-09-21: tracking follow (Stufe 3b) -- `rewireKiwiSdrTrackingForSlice` / `updateKiwiSdrTrackingForSlice` carry over what upstream's `updateKiwiSdrVirtualTrackingForSlice` and its per-slice connects in `MainWindow_Wiring.cpp` do, wired per assignment instead of per slice, without virtual antennas / band recall. 2026-09-27: upstream's `cwPitchChanged` connect now has a counterpart (`RadioModel::cwPitchChanged`, Longpath's CW pitch setter). |
| `src/gui/WaterfallHistoryBuffer.h`, `.cpp` | `src/gui/WaterfallHistoryBuffer.{h,cpp}` | `31b29583` | 2026-08-27 | Namespace change only. |
| `src/gui/applets/KiwiSdrApplet.h`, `.cpp` | `src/gui/KiwiSdrApplet.{h,cpp}` | `31b29583` | 2026-08-27 | Directory path rebased onto `gui/applets/` to match Longpath's applet layout convention; otherwise namespace change only. |
| `src/gui/widgets/SliceColors.h` | `src/gui/SliceColors.h` | `0cd4559` | 2026-08-18 | The four per-slice colours (A cyan / B magenta / C green / D yellow). Extracted from a static `VfoWidget` method into its own header so it survives that class's later deletion; content unchanged. |
| `src/asr/AsrSegmenter.h`, `.cpp` | `src/asr/AsrSegmenter.{h,cpp}` | `31b29583` | 2026-08-2x | Voice-activity segmentation feeding the ASR backend. Namespace change only. |
| `src/asr/IAsrBackend.h` | `src/asr/IAsrBackend.h` | `31b29583` | 2026-08-2x | Backend interface. Namespace change only. |
| `src/asr/IVad.h` | `src/asr/IVad.h` | `31b29583` | 2026-08-2x | VAD interface. Namespace change only. |
| `src/asr/RemoteAsrBackend.h`, `.cpp` | `src/asr/RemoteAsrBackend.{h,cpp}` | `31b29583` | 2026-08-2x | Remote (network) ASR backend implementation. Namespace change only. |
| `src/gui/AsrTapPolicy.h` | `src/gui/AsrTapPolicy.h` | `31b29583` | 2026-08-2x | Namespace change only. |

The three rows below are structural derivatives, not line-by-line
ports — each file's own header already says so; this closes the same
2026-09-08 registration gap for files the full-tree sweep also flags
via inline AetherSDR citations.

| `src/core/strip/StripChain.h` | `src/core/AudioEngine.cpp` (`defaultChain()`) | `31b29583` | 2026-08-08 | Longpath-original chain runner (transmit audio here doesn't pass through an AudioEngine the way AetherSDR's does); the stage ORDER and stage SET (gate → EQ → de-esser → compressor → tube → PUDU → reverb → limiter) follow AetherSDR's `defaultChain()`. |
| `src/gui/applets/StripWindow.h` | `AetherialAudioStrip` + nine `Strip*Panel` classes | `31b29583` | 2026-08-09 | Longpath-original window (same AudioEngine-independence reason as StripChain above); control sets and their ranges come from the already-ported stage headers, not from this file directly. |
| `src/gui/applets/StripGraphics.h` | (none — draws over already-ported DSP) | `31b29583` | 2026-08-09 | Longpath-original visualisation; the curve/bar values it draws come from the already-ported `ClientEq`/stage classes' own analytic functions, not a separate model. |
| `src/gui/applets/eq/ClientEqApplet.h` | `src/gui/ClientEqApplet.h` | `31b29583` | 2026-08-09 | Longpath-original stand-in for exactly one two-value enum (`Path`) that the ported `StripEqPanel` names in its public signals/members — porting the whole (receive-side, unused-here) applet just to obtain the enum would import a widget nobody would ever show. Both enum values kept (including the unused one) so a persisted setting never silently renumbers. |
| `src/gui/applets/eq/EqPalette.h` | (none — colour substitution table for the ported EQ widgets) | `31b29583` | 2026-08-09, extended 2026-08-11 | Longpath-original. The equaliser widgets in this directory are AetherSDR's, ported verbatim; this is the one reviewable colour-substitution table they all reference, so a future re-sync stays a copy instead of a hand-merge across five files. |
| `src/gui/WindowChrome.h` | `src/gui/FloatingContainerWindow.{h,cpp}` | `31b2958` | 2026-08-20 | Longpath-original frameless-window titlebar + resize-handle chrome; structurally modeled on AetherSDR's file, which pairs the same two parts (a draggable bar, a resize handle) atop a frameless window. |
| `src/core/dsp/FftwPlannerLock.h`, `.cpp` | `src/core/dsp/FftwPlannerLock.{h,cpp}` | `7f68dda0` | 2026-09-22 | Namensraum; die Aufzaehlung der Aufrufstellen im Kopf ist Longpaths eigene (FFTEngine, WidebandFftEngine, RxChannel, WDSP-Kanaele und der WDSPwisdom-Faden). Die Sperren selbst sind Wort fuer Wort dieselbe Loesung: je Genauigkeit ein prozessweiter Mutex, gehalten ueber Belegung, Plan, Verwerfen und Wissenszugriff, nie ueber fftw_execute. |
| `src/gui/ScopedChildWidget.h` | `src/gui/ScopedChildWidget.h` | `b9e96a94` | 2026-09-22 | Namensraum; die Begruendung im Kopf ist ausgeschrieben und nennt Longpaths eigenen Absturz vom 2026-08-30. Die Klasse selbst ist unveraendert: QPointer auf ein Kind auf dem Haufen, Freigabe im Destruktor nur wenn es noch da ist. |

## Flex-Treiber Stufe 1 (2026-10-18)

Erkennung und Befehlskanal einer FlexRadio-Maschine. AetherSDR ist hier
**Alleinquelle**: Thetis spricht kein SmartSDR-Protokoll, es gibt keinen
C#-Urtext, gegen den man übersetzen könnte. Dieselbe Lage wie beim
RTTY-Dekoder und bei der Automatisierungsbrücke.

Die Satzlehre (V/H/C/R/S/M) ist zeichengetreu übernommen, bis hin zum
Hinweis, warum ein Ergebniscode nicht als `int` gelesen werden darf.
Der 28-Byte-Kopf des Erkennungsrufs stammt NICHT von AetherSDR (dessen
Leser kennt keinen Kopf), sondern aus dem eigenen Baum,
`FlexRadioDiscoveryBroadcaster.cpp:281-297`, am 2026-10-18 gegen die
echte FLEX-8400 nachgemessen.

Die GUI-Client-Anmeldung ist mitportiert, samt dem Weg, der eine
Vorgabescheibe anlegt, wenn die Maschine keine hat
(`RadioModel::createPanadapter` / `createDefaultSliceOnPan` und
`SliceRecreatePolicy`). Der Grund steht in §4 des Entwurfs: `slice list`
kam an der echten 8400 LEER zurück — ohne GUI-Client hat die Maschine
überhaupt keine Scheiben, also auch keine Frequenz zu lesen.

Was bewusst NICHT portiert ist: der Verdrängungsschutz beim
Wiederverbinden (`reclaim-eviction guard`, `RadioModel.cpp:6580` — Stufe 1
verbindet sich nicht wieder), die Demo-/Synthetikzweige, die
Multi-Flex-Verwaltung, `client low_bw_connect`,
`enforce_network_mtu`, `keepalive enable`, die zehn weiteren
`sub`-Themen, Keepalive-Ping und die RTT-Messung über `TCP_INFO`, und
alles an Strömen (`PanadapterStream`, 2279 Zeilen) — das ist Stufe 2.
Gesendet wird nichts: kein `xmit`, keine TX-Scheibe.

Entwurf und Messprotokoll:
`docs/architecture/2026-10-18-flex-stufe1-design.md`.

| NereusSDR file | AetherSDR source | Rev | Ported | Notes |
|---|---|---|---|---|
| `src/core/FlexRadioDiscovery.h`, `.cpp` | `src/core/RadioDiscovery.{h,cpp}` | `d58e2b8a` | 2026-10-18 | Namensraumwechsel. Übernommen: der Feldsatz des Rufs, `cleanDiscoveryValue` / `splitDiscoveryListValue` (Steuerzeichen raus, DEL→Leerzeichen in Listenwerten), die Zerlegung an Leerzeichen und am ersten `=`, der Auffrischen-statt-Anlegen-Abgleich (`upsertRadio`) und die 5-Sekunden-Vergessensfrist (`STALE_TIMEOUT_MS`, gefegt im halben Takt). Abweichungen, alle gemessen: (1) Kopfprüfung auf die VITA-Kennung in Byte 8-15 statt „ganzes Datagramm als Text" — der Kopf steht im eigenen Baum; (2) Liste nach MAC statt nach Seriennummer, weil Longpaths `RadioInfo` MAC-geschlüsselt ist (MAC aus `radio_license_id`, Seriennummer als Rückfall); (3) vierzehn Schlüssel ergänzt, die eine echte Maschine zusätzlich sendet, darunter die drei, die AetherSDRs Leser falsch erwartet (`inuse` → `inuse_ip`/`inuse_host`, `mf_enable` → `licensed_clients`/`available_clients`, `max_licensed_version` ist „v3" und keine Zahl); (4) Eigenruf-Filter über die Absenderadresse — Longpath ruft auf demselben Port selbst aus und stand sonst in seiner eigenen Liste. Nicht übernommen: `RadioBindSettings` / Bind-Modus, die Bind- und Re-Bind-Wiederholschleifen, `setConnected(connected, remote)`, `displayName()`, die Gateway-Felder (`family`, `versionLabel`, `bands`, `isRouted`). |
| `src/core/FlexRadioConnection.h`, `.cpp` | `src/core/CommandParser.{h,cpp}`; `src/core/RadioConnection.{h,cpp}`; `src/models/RadioModel.cpp:6523-6596`; `src/core/backends/flex/FlexBackend.cpp:724-745` | `d58e2b8a` | 2026-10-18 | Namensraumwechsel; `ParsedMessage` → `FlexLine`, `MessageType` → `FlexLineType`, `MessageSeverity` → `FlexSeverity`, `LogManager` → lokale `Q_LOGGING_CATEGORY(lcFlexCmd)`. Zeichengetreu: `parseKVs`, `parseLine` (alle sechs Satzarten, die Objektgrenze im S-Satz = letztes Leerzeichen VOR dem ersten `=`, die Schwere in Bit 24-25 des M-Satzes per FlexLib `Radio.cs:4498-4516`), `buildCommand`, die Zeilenaufsammlung samt 16-MB-Deckel, der Zustandswechsel am H-Satz, das Heraushalten von `\|gps ` aus dem Protokoll. `resultCode` ist `quint32` statt `int` — AetherSDRs eigener Kommentar an dieser Stelle (`CommandParser.cpp:63-70`) begründet, warum ein `int` eine schwere Ablehnung still in Erfolg verwandelt; hier ist der Typ von Anfang an richtig, statt den Bitmustertrick zu wiederholen. `RF_frequency` wird nach der dort begründeten Regel gelesen (fehlend oder unlesbar ⇒ nichts, niemals 0 Hz). Nicht übernommen: der Verdrängungsschutz beim Wiederverbinden, `client low_bw_connect`, `enforce_network_mtu`, `keepalive enable`, die zehn weiteren `sub`-Themen, `gracefulDisconnect`, der Demo-/Synthetikbetrieb, `kernelRttMs()` (TCP_INFO auf drei Plattformen), der Worker-Thread-Aufbau (`init()` nach `moveToThread`) — Stufe 1 läuft auf dem Hauptfaden. |
| `src/core/FlexRadioConnection.{h,cpp}` — Anmeldung + Vorgabescheibe | `src/models/RadioModel.cpp` — `registerAsGuiClient` (`:6509`), die Anmeldefolge (`:6523-6596`), `createPanadapter` (`:4918`), `createDefaultSliceOnPan` (`:11186`); `src/models/SliceRecreatePolicy.h`; `src/models/RadioStatusOwnership.h:27-60` (`normalizedFlexId`, `parsePanafallCreatePanId`); `src/core/AppSettings.cpp:1256` (Form der GUI-Kennung) | `d58e2b8a` | 2026-10-18 | Aus `RadioModel` in die Verbindung gezogen, weil Longpath dort kein Flex-Modell hat, an das sich die Folge hängen könnte. Übernommen: die Reihenfolge (`client program` VOR `client gui` — AetherSDR begründet sie an einem echten Fehler, Bericht 2447), das Behalten der von der Maschine zurückgemeldeten Kennung, die „keine Scheibe ⇒ Panadapter anlegen, dann Scheibe"-Kette mit dem Rückfall `display panafall create` → `panadapter create`, die Vorgaben 14.225000 MHz / `ANT1` / `USB` aus `SliceRecreatePolicy::Decision`, und die Regel „vorhandene Scheiben nicht verdoppeln" (deren #3212). Abweichungen: die GUI-Kennung wird injiziert statt aus `AppSettings` gelesen (die Klasse soll ohne Einstellungen prüfbar bleiben; sie meldet die verwendete Kennung über `guiClientIdChosen`); `SliceRecreatePolicy::decide()` ist nicht portiert, weil Stufe 1 keine „letzte Frequenz" und keinen wiederhergestellten Panadapter kennt, auf die der Entscheider zugreifen würde — es bleibt bei der Vorgabe; `setMayCreateDefaultSlice(false)` ist Longpath-eigen (eine Messung, die auf der Maschine nichts ändern darf); die Antwortzuordnung (Folgenummer → Rückruf) sitzt hier statt in einem Modell, weil die Verbindung auf dem Hauptfaden liegt und die Anmeldefolge gerade aus „warte auf die Antwort, dann weiter" besteht. |
| `src/core/FlexVitaReader.h`, `.cpp` | `src/core/PanadapterStream.cpp` — `decodeFFT` (`:893-998`), `decodeWaterfallTile` (`:1017-1104`), `decodeNarrowAudio` (`:1123-1161`), Paketklassen (`:84-85`, `PanadapterStream.h:24-33`); `src/core/VitaBinCoverage.h` (ganz); `src/core/VitaTileFrequency.h` (ganz) | `d58e2b8a` | 2026-10-18 | Namensraumwechsel. Aus der Socket-Klasse **herausgezogen**: dort liegen Lesen, Rahmenbau, Telemetrie, Opus, DAX, PLC und WAN-Anmeldung in einer Klasse, hier ist es ein reiner Leser ohne Netz — Qt-Signale durch Rückgabewerte ersetzt (`std::optional<Frame>` / `<Row>`), damit ohne Ereignisschleife gegen den Mitschnitt geprüft werden kann. Zeichengetreu übernommen: die Unterkopf-Feldsätze (FFT 12 Byte, Kachel 36 Byte inkl. `LineDurationMS` bei Offset 16, das AetherSDRs eigener Leser überspringt und nur im Satzbau-Kommentar führt), `boundedVitaPayloadBinCount`, `VitaBinCoverage` (Paketzahlen können Vollständigkeit nicht belegen), `hasZeroFilledFftGrowthSuffix` + `FftGrowthSuffixGuard`, die bedingungslose Festkomma-Deutung Hz × 2²⁰ samt der dort dokumentierten Fehlergeschichte, die Bin→dBm-Rechnung mit BEIDEN Klammerungen, `(qint16)/128` für die Kachelwerte, und die zwei Rücksetzbedingungen des Zeilenbaus samt Schutzgrenzen (GHSA-7gvg-x594-pprq). Nicht übernommen: Socket, Bind- und WAN-Anmeldung, Opus, DAX-TX, `PerfTelemetry`, die `0x8002`-Messwerte und die schmale Tonklasse `0x0123` (nicht gemessen). Benannte Abweichung: die Kachelwerte heißen `colourValue`, nicht `dbm` — gemessen ist, dass sie keine dBm sind (bei geänderter dBm-Spanne Byte für Byte gleich), und die Vorlage sagt an ihrem Satzbau dasselbe („typical noise floor ~96-106, colour-mapped"). Messprotokoll: `docs/protocols/flex-vita49-gemessen.md`. **Nachtrag 2026-10-30:** `PacketLossConcealment` ist inzwischen doch geholt — eigene Zeile unten, nachdem der Verlust gemessen war. |
| `src/core/FlexVitaStream.h`, `.cpp` | `src/core/PanadapterStream.{h,cpp}` — `start` (`:200-287`), `onDatagramReady` / `processDatagram` (`:571-890`), `setDbmRange` / `setYPixels` (`:522-570`) | `d58e2b8a` | 2026-10-18 | Namensraumwechsel. Nur Sockel und Verteilung — das Lesen und der Rahmenbau liegen in `FlexVitaReader`. Übernommen: ein UDP-Port für alle Klassen, die Anmeldung per **Null-Byte an die Maschine auf 4992** (sie lernt IP:Port aus der Absenderadresse), die Verteilung an der Paketklasse mit stillem Fallenlassen alles Unbekannten, und der Maßstab je Strom. Longpath-eigen: `start()` gibt den gebundenen Port **zurück**, statt `client udpport` selbst zu schicken — den Befehlskanal hat nur der Aufrufer. Nicht übernommen: WAN-Anmeldung samt Ping-Erhaltung, Opus, DAX-TX, `PerfTelemetry`, Empfangspuffergröße, der Worker-Thread-Aufbau und das Neubinden nach Port-Streit. **Nachtrag 2026-10-30:** `PacketLossConcealment` ist inzwischen doch geholt — eigene Zeile unten, nachdem der Verlust gemessen war. |
| `src/core/FlexLueckenfuellung.h`, `.cpp` | `src/core/PacketLossConcealment.{h,cpp}` (ganz) | `d58e2b8a` | 2026-10-30 | Namensraumwechsel AetherSDR → `Longpath::FlexVita`. **Beim Port der Stufe 2 am 2026-10-18 bewusst weggelassen** (siehe die zwei Zeilen darueber, „Nicht uebernommen: … `PacketLossConcealment`“) — ohne Messung war nicht bekannt, ob ueberhaupt Pakete fehlen, und eine Fuellung ohne Verlust versteckt nur Fehler. Am 2026-10-29 gemessen (PR #348): an Martins FLEX-8400 ueber 2,4-GHz-WLAN fehlen durchgehend 1,2 % der Pakete, auf dem Tonstrom 441 von 35 105 in drei Minuten; Kabel ist ausgeschlossen (Betreiber: „nur wlan“). Zeichengetreu uebernommen: `AudioPlcState` Feld fuer Feld (als `Lueckenzustand`), die Kosinus-Blende hinunter und hinauf, `kFadeFrames = 48` (~2 ms bei 24 kHz — die Flex liefert ebenfalls 24 kHz, gemessen), `kMaxConcealPackets = 8` samt ihrer Begruendung als Decke gegen das Verlaengern von Stille, und die Reihenfolge der Zustandspflege am Ende (Rand und Rahmenzahl aus der AUSGABE, `pendingMissed` auf 0 — auch auf dem Weg ohne Fuellung). Der eigene `kPi` ebenfalls, mit der Begruendung der Vorlage im Wortlaut (MSVC und `_USE_MATH_DEFINES`); gilt fuer Longpath genauso, weil Windows mit MSVC baut. Benannte Abweichung: arbeitet auf `QVector<float>` statt `QByteArray`, weil der Flex-Tonstrom in Longpath so durch die Signale geht — dieselbe Rechnung, ohne `reinterpret_cast`. Nicht uebernommen: der Opus-Zweig und der Weg ueber `decodeReducedBwAudio` (beide gibt es in Longpath nicht). Prueflauf `tests/tst_flex_lueckenfuellung.cpp` mit Gegenprobe gegen die alte Fassung (Pegelwechsel: alt springt 1,6, mit Fuellung unter 0,05). |
| `src/core/FlexVitaReader.h`, `.cpp` — Nachzügler | `src/core/VitaBinCoverage.h` — `isLateVitaFrame`; `src/core/backends/flex/PanadapterStream.cpp` — `decodeFFT`, `decodeWaterfallTile` (#6886) | `adc4e4a9f` | 2026-11-30 | Ein Paket, dessen Rahmenzähler bzw. Zeitcode 1–8 hinter dem laufenden liegt, fällt weg, statt den Zusammenbau neu zu beginnen (`FlexVita::istNachzuegler`); gezählt in `packetsLate()`. Übernommen: der begrenzte, vorzeichenlose Rückblick (Abweichung von FlexLib `Panadapter.cs:805`, das ohne Grenze verwirft). Longpath-eigen: die Prüfung greift erst, wenn schon ein Rahmen begonnen wurde. Nicht übernommen: `m_frameMutex` (Longpath liest auf dem Hauptfaden) und die Anzeige in den Netzdiagnosen. |
| `src/core/FlexVitaStream.h`, `.cpp` — Rückweg offen halten | `src/core/backends/flex/PanadapterStream.cpp` — LAN-Keepalive an Gerät:4993 (#6704) | `2a6ee37ec` | 2026-11-30 | Ein Byte von der Empfangsbuchse an den Quellport der Maschine (4993), beim Start und alle 5 s, damit eine zustandsbehaftete Firewall die VITA-Ströme als Antwort durchlässt. Die Anmeldung an 4992 bleibt. Nicht übernommen: IPv6, Neubinden nach Port-Streit, WAN. |
| `src/core/FlexRadioConnection.h` — `FlexNetzMtu` (Aufruf in RadioModel beim Anmelden) | `src/core/NetworkMtuPolicy.h`, `src/core/TailnetAddress.h` (#6319); Befehl aus `src/core/backends/flex/FlexSetupControls.cpp:83` | `5dde3f9f1`, `871a2efed` | 2026-11-30 | `client set enforce_network_mtu=1 network_mtu=<n>`: 1200 über ein Tailnet (100.64.0.0/10, fd7a:115c:a1e0::/48), sonst der Wert aus `FlexNetzMtu` (576–9000). **Abweichung:** ohne Tailnet und ohne Einstellung schickt Longpath weiterhin nichts (AetherSDR: immer, Vorgabe 1450), damit ein tragender Weg unverändert läuft. Keine Bedienfläche. |
| `src/core/FlexApdState.h`, `.cpp` — `state` | `src/core/backends/flex/FlexBackend.cpp`, `src/models/TransmitModel.cpp` (#6659) | `4944fe5cd` | 2026-11-30 | SmartSDR 4.3: `state=OFF/IDLE/TRAINING/ACTIVE/HOLD/FAULT` nach Namen gelesen; sobald gemeldet, gilt für „Kurve trägt" nur noch ACTIVE/HOLD statt `equalizer_active`. Nicht übernommen: der Abgleich der Zeile mit Antenne/Frequenz/Leistung der Sendescheibe. Am Gerät nicht gemessen (dort 4.2.20). |
| `src/gui/MainWindow_Flex.cpp` | (keine — Longpath-original) | — | 2026-10-18 | Longpath-original; der Zuschnitt folgt `MainWindow_KiwiSdr.cpp` (875 Zeilen) und `MainWindow_SunSdr.cpp` (849) und ist kleiner als beide, weil ein Flex kein Profilverwaltungswerk braucht. Benutzt die vorhandenen Eingänge für fremde Quellen: `AudioEngine::rxBlockReady` über ein neues `feedFlexAudioData` und `SpectrumWidget::updateKiwiSpectrumDbm`. Der zweite heißt historisch `kiwi…`, ist aber der allgemeine Eingang für fertige dBm-Bins — das ist eine Namensschuld, im Kopf der Datei benannt. Dazu lernen die zwei vorhandenen Scheibenwähler (`MainWindow_SunSdr.cpp`, `MainWindow_KiwiSdr.cpp`) den Flex-Anspruch: er ist über `streamIndex()` ebenso unsichtbar wie ihre eigenen, und ohne das könnte eine Scheibe zwei Erzeuger bekommen. |
| `src/core/AudioEngine.{h,cpp}` — `feedFlexAudioData` & Co. | `src/core/AudioEngine.cpp` — `feedSunSdrAudioData` (`:2411-2448`) | `d58e2b8a` | 2026-10-18 | Dritter fremder Toneingang nach demselben Muster: Wandler je Scheibe, der die Rate mitträgt, Neubau bei Ratenwechsel, dann `rxBlockReady`; die Scheibe wird „opportunistisch" im Mix, damit ein Netzaussetzer nicht den ganzen Ton anhält. Rate als Parameter statt fest im Wandler, obwohl am Gerät 24 012,3 Hz über 24 s gezählt wurden — gezählt, nicht aus einem Protokollfeld gelesen, also EINE Stelle zum Ändern. |
