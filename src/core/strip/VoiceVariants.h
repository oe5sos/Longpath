// =================================================================
// src/core/strip/VoiceVariants.h  (Longpath)
// =================================================================
//
// Longpath-original.
//
// Kleine Abwandlungen der EIGENEN Kette nach der Stimmpruefung.
//
// Am 2026-10-09 wurden von Grund auf errechnete Ketten verworfen
// (siehe BroadcastOptimizer.h). Deshalb aendert hier jede Variante nur
// wenige, benannte Dinge an dem, was der Betreiber selbst eingestellt
// hat, und wird nur angeboten, wenn die Aufnahme dafuer spricht
// (Martin, 2026-12-13: „Ja, so bauen").
// =================================================================

#pragma once

#include "core/VoiceAnalyzer.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace Longpath {

class StripChain;

namespace VoiceVariants {

enum class Kind { Louder, Clearer, Calmer };

struct Variant {
    Kind        kind{Kind::Louder};
    QString     name;       ///< englisch, fuer Sprache::T
    QStringList changes;    ///< dito, was sich an der eigenen Kette aendert
};

/// Die passenden Varianten; leer, wenn es nichts zu verbessern gibt.
QVector<Variant> propose(const VoiceAnalysis& a, const StripChain& own);

/// Die Aenderungen einer Variante an einer Kette, die die eigene
/// Einstellung schon traegt.
void apply(Kind kind, const VoiceAnalysis& a, StripChain& chain);

/// Eine Aufnahme durch die Kette rechnen. Zwei Durchgaenge: die
/// automatische Verstaerkung und die Regler sollen beim zweiten schon
/// stehen, sonst beginnt jede Variante leise.
void render(StripChain& chain, float* samples, int frames);

} // namespace VoiceVariants
} // namespace Longpath
