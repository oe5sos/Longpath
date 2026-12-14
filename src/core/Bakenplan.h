#pragma once

// =================================================================
// src/core/Bakenplan.h  (Longpath)
// =================================================================
//
// Longpath-original.
//
// Das NCDXF/IARU International Beacon Project: wer sendet wann auf
// welcher Frequenz, und was genau in den zehn Sekunden zu hoeren ist.
// Reine Funktionen, keine Uhr, kein Geraet.
//
// ── Woher die Zahlen stammen (abgerufen am 2026-12-08) ──────────────
//
// Nichts davon steht hier aus dem Gedaechtnis:
//
//   Bakenliste, Reihenfolge, Locator, Frequenzen
//       https://www.ncdxf.org/beacon/beaconlocations.html
//       „The slot indicates the order of transmission." / „The beacons
//       transmit on 5 frequencies: 14.100, 18.110, 21.150, 24.930,
//       28.200 MHz in a 3 minute cycle …"
//       Die Seite schreibt die Null als „Ø" (FN3Øas, GFØ5tj).
//
//   Signalform
//       https://www.ncdxf.org/beacon/
//       „A transmission consists of the callsign of the beacon sent at
//       22 words per minute followed by four one-second dashes." /
//       „The callsign and the first dash are sent at 100 watts. The
//       remaining dashes are sent at 10 watts, 1 watt and 100
//       milliwatts."
//       https://www.ncdxf.org/beacon/beaconcontroller.html
//       „Each code element or dot time is 54 milliseconds long." / „The
//       rig is nominally keyed at the start of the appropriate ten second
//       period. The callsign is sent, followed by a word space, followed
//       by four one-second dashes separated by letter spaces."
//
//   Ausrichtung nach UTC
//       https://www.ncdxf.org/beacon/ibp.pdf (gedruckte Tabelle, von der
//       Seite „beaconprograms.html" verlinkt): die erste Zeile gilt bei
//       00:00, 03:00, 06:00 … jeder Stunde, mit 4U1UN auf 14,100,
//       YV5B auf 18,110, OA4B auf 21,150, LU4AA auf 24,930 und CS3B auf
//       28,200 MHz. Dasselbe sagt die Steuerungsfirmware
//       (https://www.ncdxf.org/beacon/source.txt): Versatz je Bake
//       (10 * N) - 11 Sekunden im 180-s-Zyklus.
//       Die Tabelle ist von 2005 und nennt fuer Hawaii noch KH6WO; die
//       heutige Liste (beaconlocations.html) nennt KH6RS.
//
// Wer gerade abgeschaltet ist, steht NICHT hier -- das aendert sich.
// Die Datei dafuer ist https://www.ncdxf.org/beacon/IBPStatus.csv
// (parseStatus unten).
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QVector>

#include <array>

namespace Longpath::Bakenplan {

inline constexpr int kBaken   = 18;
inline constexpr int kBaender = 5;
/// Eine Aussendung: 10 s je Bake und Band.
inline constexpr int kSlotMs = 10000;
/// 18 Baken zu 10 s -- „in a 3 minute cycle".
inline constexpr int kZyklusMs = kBaken * kSlotMs;

/// Dauer eines Punktes (beaconcontroller.html: 54 ms, 22,22 WPM).
inline constexpr int kPunktMs = 54;
/// Die vier Striche: je eine Sekunde.
inline constexpr int kStrichMs = 1000;
inline constexpr int kStriche  = 4;

/// Die fuenf Frequenzen, in der Reihenfolge, in der eine Bake sie
/// durchlaeuft („steps to the next higher band").
inline constexpr std::array<double, kBaender> kFrequenzHz{
    14100000.0, 18110000.0, 21150000.0, 24930000.0, 28200000.0};

/// „20m", „17m" …
QString bandName(int band);
/// Sendeleistung des k-ten Strichs in Watt: 100, 10, 1, 0.1.
double strichWatt(int strich);

struct Bake {
    const char* call;
    const char* gebiet;   ///< DXCC-Gebiet, wie die Seite es nennt
    const char* ort;
    const char* locator;  ///< sechsstellig, Null als „0"
};

/// Die 18 Baken in ihrer Sendereihenfolge (Platz 1 = Index 0).
const std::array<Bake, kBaken>& baken();
/// Index der Bake mit diesem Rufzeichen, -1 wenn keine.
int indexVon(const QString& call);

// ── Der Plan ────────────────────────────────────────────────────────

/// Welcher der 18 Plaetze (0..17) zur Zeit `utcMs` laeuft. Die Zyklen
/// beginnen zu jeder vollen Stunde und alle drei Minuten danach; weil
/// ein Tag durch 180 s teilbar ist, genuegt die Unix-Zeit.
int slotImZyklus(qint64 utcMs);
/// Beginn der laufenden 10 s.
qint64 slotBeginnMs(qint64 utcMs);
/// Beginn des laufenden Zyklus.
qint64 zyklusBeginnMs(qint64 utcMs);
/// Die Bake, die im Platz `slot` auf Band `band` sendet.
int bakeImSlot(int slot, int band);
/// Der Platz im Zyklus, in dem Bake `bake` auf Band `band` sendet.
int slotDerBake(int bake, int band);

// ── Was in den zehn Sekunden zu hoeren ist ──────────────────────────

struct Taste {
    int vonMs;   ///< ab Slotbeginn
    int bisMs;
};

/// Jedes Element des Rufzeichens (Punkt oder Strich), 100 W.
QVector<Taste> rufzeichenElemente(const QString& call);
/// Die vier Ein-Sekunden-Striche: Wortabstand nach dem Rufzeichen,
/// dazwischen Buchstabenabstand.
std::array<Taste, kStriche> striche(const QString& call);

// ── Betriebsstand ───────────────────────────────────────────────────

struct Betrieb {
    bool aus{false};
    int  fussnote{0};   ///< 0 = keine; Texte in IBPStatusFootnotes.csv
};

/// Liest IBPStatus.csv: erste Zeile Zeitstempel, danach
/// `call,status,footnote`. Nur bekannte Rufzeichen; „OFF" gilt als aus.
QHash<QString, Betrieb> parseStatus(const QByteArray& csv);

} // namespace Longpath::Bakenplan
