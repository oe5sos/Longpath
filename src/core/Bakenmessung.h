#pragma once

// =================================================================
// src/core/Bakenmessung.h  (Longpath)
// =================================================================
//
// Longpath-original.
//
// Aus zehn Sekunden Empfangston die Frage beantworten: war die Bake zu
// hoeren, und bis zu welcher Leistungsstufe? Eine reine Funktion, ohne
// Uhr und ohne Geraet -- siehe Bakenmonitor fuer den Ablauf.
//
// ── Warum aus dem Ton und nicht aus dem S-Meter ─────────────────────
//
// Der Ton liegt an beiden Wegen an (FLEX und OpenHPSDR), ueber denselben
// Abgriff. Und er traegt weit mehr: ein Fenster von 100 ms hat 15 Hz
// Rauschbandbreite, ein S-Meter misst den ganzen Durchlass. Gerade die
// schwachen Striche (1 W, 0,1 W) gaeben sonst nichts her.
//
// Gemessen wird immer das VERHAELTNIS zum Rauschen im selben Fenster.
// Damit ist es egal, was AGC und Lautstaerke mit dem Pegel machen.
//
// ── Wie ─────────────────────────────────────────────────────────────
//
// 1. Ton auf 6 kHz herunter, Fenster 100 ms alle 20 ms, Bins alle 5 Hz
//    rund um den erwarteten Ton. Rauschen je Fenster = Median der Bins.
// 2. Eine Schablone aus dem Rufzeichen (Punkte und Striche, 54 ms je
//    Punkt) und dem ersten Strich -- alles mit 100 W gesendet -- gegen
//    jeden Bin und jeden Zeitversatz.
// 3. In den Pausen der Bake muss es ruhig sein.  Daran scheitern ein
//    stehender Pfeifton, ein fremdes CW-QSO und eine Aussendung zur
//    falschen Zeit.
// 4. Mit dem gefundenen Bin und Versatz die vier Striche einzeln.
//
// WER sendet, sagt allein der Zeitplan (UTC), nicht das Rufzeichen: die
// Rechneruhr muss auf etwa eine Sekunde stimmen.
//
// Die Schwellen sind nicht geraten: tst_bakenmessung faehrt sie gegen
// reines Rauschen (keine einzige Meldung) und gegen Signale mit
// bekanntem Stoerabstand.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
//   2026-12-08 — Rohwerte fuers Protokoll.  Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "core/Bakenplan.h"

#include <QString>

#include <array>

namespace Longpath::Bakenmessung {

/// Abtastrate des Tons, so wie ihn die AudioEngine abgibt.
inline constexpr int kRate = 48000;

/// Ab diesem Anteil (linear, Signal zu Rauschen in 15 Hz) passt die
/// Schablone. Reines Rauschen erreicht ueber alle Bins und Versaetze
/// hoechstens rund 1,0 (tst_bakenmessung misst es).
inline constexpr float kSchwelleSchablone = 1.6f;
/// Und so viel mehr als Rauschen muss ein einzelner Strich haben. Reines
/// Rauschen, ueber eine Sekunde gemittelt, streut um rund 0,32.
inline constexpr float kSchwelleStrich = 1.3f;

struct Auftrag {
    QString call;            ///< die Bake, die in diesem Slot sendet
    double  tonHz{1000.0};   ///< wo der Traeger im Ton liegen soll
    double  suchHz{250.0};   ///< so weit daneben wird gesucht
};

enum class Befund {
    Gehoert,
    Nichts,      ///< gemessen, aber nichts da
    OhneDaten    ///< nicht gemessen (kein Ton, gesendet, abgebrochen)
};

struct Ergebnis {
    Befund befund{Befund::OhneDaten};
    /// Wie weit herunter zu hoeren war: 0..4 (100, 10, 1, 0,1 W),
    /// vom 100-W-Strich an gezaehlt.
    int striche{0};
    /// Stoerabstand des 100-W-Strichs in 500 Hz Bandbreite (dB).
    float snrDb{0.0f};
    /// Dasselbe je Strich; nur fuer die ersten `striche` gueltig.
    std::array<float, Bakenplan::kStriche> strichDb{};
    double tonHz{0.0};       ///< wo der Traeger gefunden wurde
    int    versatzMs{0};     ///< wann die Aussendung ankam
    float  guete{0.0f};      ///< Schablonenwert

    // Nur fuers Protokoll: woran man sieht, ob die Messung ueberhaupt
    // arbeitet.  Entschieden wird nichts danach.
    int   proben{0};             ///< uebergebene Proben (48 kHz)
    int   nullProben{0};         ///< davon exakt null (Luecken, Stille)
    float spitzeDbfs{-200.0f};   ///< groesste Probe
    float rauschenDbfs{-200.0f}; ///< Rauschboden in 500 Hz (Median der Fenster)
    const char* ohneDaten{""};   ///< bei Befund::OhneDaten: warum
};

/// `ton` ist Mono mit 48 kHz; Probe 0 gehoert zum Beginn des Slots nach
/// der Uhr (die Laufzeit des Tonwegs liegt also schon darin).
Ergebnis messe(const float* ton, int anzahl, const Auftrag& auftrag);

} // namespace Longpath::Bakenmessung
