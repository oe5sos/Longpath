// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - PskSucher: findet PSK31/PSK63-Spuren im Tonband (nur Empfang).
//
// Longpath-eigen. Martin, 2026-12-13: „das sollte automatisch gehen" --
// niemand soll die Tonlage einer Spur von Hand suchen muessen. Der Sucher
// rechnet laufend ein Spektrum (4096 Punkte bei 12 kHz, 2,9 Hz je Bin,
// Hann-Fenster, gleitend gemittelt), glaettet es ueber die Breite einer
// PSK31-Spur und meldet schmale Erhebungen, die deutlich ueber dem Median
// des Bandes stehen. Breite Signale (Sprache, FT8-Bloecke) fallen heraus,
// weil ihre Nachbarschaft nicht abfaellt.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#pragma once

#include <QVector>

#include <vector>

namespace Longpath {

class PskSucher {
public:
    static constexpr int    kPunkte    = 4096;
    static constexpr int    kRate      = 12000;
    static constexpr double kVonHz     = 250.0;
    static constexpr double kBisHz     = 2900.0;

    PskSucher();

    /// Eingang: 12 kHz mono.
    void feed(const float* proben, int n);
    void reset();

    /// Tonlagen der gefundenen Spuren in Hz, die staerkste zuerst.
    /// breiteHz: halbe Breite einer Spur (PSK31 ~18, PSK63 ~36).
    QVector<double> kandidaten(double breiteHz = 18.0, int hoechstens = 8) const;

    /// Anzahl der bisher gerechneten Spektren.
    int spektren() const { return m_spektren; }

private:
    void rechne();

    std::vector<float>  m_puffer;
    int                 m_pos{0};
    std::vector<double> m_fenster;
    std::vector<double> m_leistung;   // kPunkte/2, gemittelt
    int                 m_spektren{0};
};

} // namespace Longpath
