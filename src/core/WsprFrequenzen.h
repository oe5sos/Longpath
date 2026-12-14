// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - WsprFrequenzen: wo WSPR auf jedem Band liegt.
//
// Dial-Frequenzen fuer USB (Ton 1400-1600 Hz, Mitte 1500 Hz), wie sie
// WSJT-X in `models/FrequencyList.cpp` fuehrt und wie sie wsprnet.org
// kennt. Eigene Tabelle statt DigiFrequenzen: dort haengt jede Zeile
// an FT8/FT4/FT2, und WSPR hat auf 60 m und 6 m eigene Stellen.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#pragma once

#include "models/Band.h"

#include <QtGlobal>

namespace Longpath::WsprFrequenzen {

struct Stelle {
    Band   band;
    qint64 dialHz;
};

// Region 1 gilt, wo es eine Wahl gibt: auf 60 m liegt WSPR auf 5,2872
// (WSJT-X: 5.2872), nicht auf den US-Kanaelen.
inline constexpr Stelle kStellen[] = {
    { Band::Band160m,  1'836'600 },
    { Band::Band80m,   3'568'600 },
    { Band::Band60m,   5'287'200 },
    { Band::Band40m,   7'038'600 },
    { Band::Band30m,  10'138'700 },
    { Band::Band20m,  14'095'600 },
    { Band::Band17m,  18'104'600 },
    { Band::Band15m,  21'094'600 },
    { Band::Band12m,  24'924'600 },
    { Band::Band10m,  28'124'600 },
    { Band::Band6m,   50'293'000 },
};

/// Die Dial-Frequenz in Hz, 0 wenn es auf dem Band keine gibt.
inline qint64 dialFuerBand(Band band)
{
    for (const Stelle& s : kStellen) {
        if (s.band == band) { return s.dialHz; }
    }
    return 0;
}

/// Liegt `hz` innerhalb von `toleranzHz` an einer WSPR-Stelle?
inline bool stehtAufWspr(qint64 hz, qint64 toleranzHz = 500)
{
    for (const Stelle& s : kStellen) {
        const qint64 d = hz - s.dialHz;
        if (d >= -toleranzHz && d <= toleranzHz) { return true; }
    }
    return false;
}

} // namespace Longpath::WsprFrequenzen
