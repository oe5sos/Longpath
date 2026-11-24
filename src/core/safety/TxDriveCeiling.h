// SPDX-License-Identifier: GPL-3.0-or-later
//
// src/core/safety/TxDriveCeiling.h  (Longpath-original)
//
// Harte Obergrenze fuer den Sendepegel, der zum Geraet geht.
//
// Warum es das gibt (2026-11-23): Der Betreiber sah bei FT8 auf der
// Anvelina mit wenigen Watt am Regler sofort ueber 200 W in der Anzeige.
// Die Anvelina steht im Verbinden-Fenster auf "Orion MkII" (gleiche
// Platine, vier Geraete); fuer dieses Modell steht in der PA-Tabelle der
// Platzhalter 100 = "keine Eichung, linear rechnen" (PaGainProfile.cpp,
// Hermes-Zeile). Die Rechnung von Watt auf Pegel ist dann ungeeicht.
//
// Diese Grenze haengt NICHT an der Rechnung davor. Sie sitzt an der
// letzten Stelle vor dem Draht (P1/P2 setTxDrive) und gilt fuer jeden
// Sendeweg: Sprache, FT8, TUNE, Zweiton, PureSignal. Wer mehr will,
// muss es mit Absicht in den Einstellungen anheben
// (Schluessel Safety/TxDriveCeilingPercent, 0..100); die Oberflaeche hat
// dafuer bewusst keinen Regler.
//
// Reihenfolge der Wirkung: pumpAudioVolume und alle anderen Schreiber
// rufen setTxDrive; setTxDrive ruft begrenzeSendeantrieb.

#pragma once

#include <algorithm>
#include <atomic>

namespace Longpath::safety {

/// Vorgabe: 15 Prozent der vollen Aussteuerung (38 von 255). Bei einem
/// 200-W-Geraet ist das ein Spielraum fuer FT8 mit kleiner Leistung, aber
/// weit unter dem, was jemanden ueberraschen kann.
inline constexpr int kSendeantriebDeckeProzentVorgabe = 15;

inline std::atomic<int>& sendeantriebDeckeProzentSpeicher()
{
    static std::atomic<int> wert{kSendeantriebDeckeProzentVorgabe};
    return wert;
}

/// Setzt die Grenze in Prozent (0..100). Von jedem Faden aufrufbar.
inline void setzeSendeantriebDeckeProzent(int prozent)
{
    sendeantriebDeckeProzentSpeicher().store(std::clamp(prozent, 0, 100),
                                             std::memory_order_relaxed);
}

inline int sendeantriebDeckeProzent()
{
    return sendeantriebDeckeProzentSpeicher().load(std::memory_order_relaxed);
}

/// Die Grenze als Draht-Wert 0..255.
inline int sendeantriebDecke()
{
    return (255 * sendeantriebDeckeProzent()) / 100;
}

/// Schneidet einen Pegel auf die Grenze und auf 0..255 zu.
inline int begrenzeSendeantrieb(int level)
{
    return std::clamp(std::min(level, sendeantriebDecke()), 0, 255);
}

} // namespace Longpath::safety
