// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - PskVaricode: der PSK31-Varicode (G3PLX).
//
// Die Tabelle ist die oeffentliche aus Peter Martinez' „PSK31
// Fundamentals" (G3PLX). Sie wurde aus der Beschreibung aufgeschrieben
// und danach Eintrag fuer Eintrag gegen die Tabelle aus codec2
// (`src/varicode_table.h`, Clint Turner KA7OEI nach G3PLX) geprueft:
// 128 von 128 gleich. Es ist nichts uebernommen, nur verglichen.
//
// Regeln des Codes: jedes Zeichen beginnt und endet mit 1, enthaelt
// nie zwei Nullen hintereinander; zwei Nullen trennen die Zeichen.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#pragma once

#include <QString>

namespace Longpath {

class PskVaricode {
public:
    /// Die Bitfolge eines Zeichens („1011"), leer ausserhalb 0..127.
    static QString bits(char zeichen);

    /// Zeichen zu einer Bitfolge, die mit der ersten 1 beginnt und die
    /// Trenn-Nullen NICHT enthaelt; als Zahl mit fuehrender 1 (wie
    /// `0b1011`). -1, wenn es keinen solchen Code gibt.
    static int zeichen(quint32 code);

    /// Text -> Bitfolge mit Trennern (zwei Nullen nach jedem Zeichen).
    static QString kodiere(const QString& text);
};

} // namespace Longpath
