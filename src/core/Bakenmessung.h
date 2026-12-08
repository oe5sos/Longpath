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
//    falschen Zeit.  Der Schablonenwert wird durch den Pegel in diesen
//    Pausen geteilt: wo dauernd etwas steht, zaehlt ein Ausschlag weniger.
// 4. Angenommen wird nur ein Treffer nahe am erwarteten Ton und zur
//    plausiblen Zeit, und das Rufzeichen muss auch fuer sich passen --
//    nicht allein die Sekunde des ersten Strichs.
// 5. Mit dem gefundenen Bin und Versatz die vier Striche einzeln.
//
// ── Wie streng, und was es kostet (gemessen am 2026-12-08) ──────────
//
// Anlass: an der FLEX auf 20 m ging Rauschen als 5Z4B durch (190 Hz
// neben dem Ton, 1120 ms spaet).  Alter gegen neuen Code, dieselben
// nachgebildeten Schlitze:
//   Fehlalarme, reines Rauschen          0      -> 0      (von 30 000)
//   mit 1-3 fremden getasteten Traegern  2,2 %  -> 0,3 %  (von 20 000)
//   schwaechste Bake, 9 von 10 erkannt   -11,2  -> -11,0 dB
//   jede zweite erkannt                  -12,7  -> -12,6 dB
//   (Stoerabstand des 100-W-Strichs in 500 Hz)
// Fast alles bringen Tonlage und Zeitfenster, und die kosten nichts.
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
//   2026-12-08 — Strenger: Tonlage, Zeit, Pausenpegel, Rufzeichen allein.
//                 Martin Fischer (OE5SOS), KI-gestuetzt ueber Anthropic
//                 Claude.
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
/// Soviel muss die Schablone des Rufzeichens allein erreichen -- und bei
/// starken Treffern mindestens diesen Anteil der ganzen: ein kraeftiger
/// Stoerer in der Sekunde des ersten Strichs ist sonst auch „die Bake".
/// Echte Baken kommen auf 0,64 und mehr; 0,2 laesst 7 dB Schwund zu.
inline constexpr float kSchwelleRuf = 0.8f;
inline constexpr float kRufAnteil = 0.2f;
/// So weit neben dem erwarteten Ton darf eine Bake liegen.  Die Sender
/// (TS-50 mit TCXO, IC-7200) wandern laut ncdxf.org/beacon/
/// beaconcontroller.html um „a few Hertz to tens of Hertz".
inline constexpr double kTreffHz = 100.0;
/// Und so frueh oder spaet darf sie ankommen: gesendet wird nach GPS (rund
/// 20 ms nach der Sekunde), dazu Laufweg (bis 140 ms), Tonweg und der
/// Fehler der Rechneruhr.
inline constexpr int kTreffVonMs = -150;
inline constexpr int kTreffBisMs = 750;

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

/// Warum gemessen, aber nicht als Bake angenommen.
enum class Ablehnung {
    Keine,
    KeinTreffer,     ///< nichts im plausiblen Bereich passt ueberhaupt
    GueteZuKlein,
    OhneRufzeichen,  ///< die Schablone passt, aber nicht ihr Rufzeichen
    StrichZuSchwach  ///< der 100-W-Strich hebt sich nicht ab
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
    float  ruf{0.0f};        ///< Schablonenwert des Rufzeichens allein
    float  rufNoetig{0.0f};  ///< und so viel haette er sein muessen

    /// Bei Befund::Nichts: woran es lag.
    Ablehnung abgelehnt{Ablehnung::Keine};
    /// Der staerkste Treffer ausserhalb des plausiblen Bereichs, nur wenn
    /// er den angenommenen uebertrifft (sonst 0) -- fuers Protokoll.
    float  fremdGuete{0.0f};
    double fremdTonHz{0.0};
    int    fremdVersatzMs{0};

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
