// =================================================================
// src/core/strip/StripRichtwerte.h  (Longpath)
// =================================================================
//
// Longpath-original.
//
// Je Stufe: was eingestellt ist, was dort stehen sollte, ob zu viel
// oder zu wenig, und was man dann dreht (Martin, 2026-12-13: „es
// sollte ueberall genau und detailliert beschrieben sein").
//
// Richtwerte fuer SSB-Sprache, keine Gesetze — entschieden wird mit
// dem Ohr. Sie aendern nichts an der Kette.
// =================================================================

#pragma once

#include "core/strip/StripChain.h"

#include <QString>
#include <QVector>

namespace Longpath::StripRichtwerte {

enum class Urteil { Passt, ZuWenig, ZuViel };

struct Zeile {
    QString name;      ///< englisch, fuer Sprache::T
    QString ist;       ///< Zahl mit Einheit, oder „on"/„off"
    QString soll;
    Urteil  urteil{Urteil::Passt};
    QString tat;       ///< englisch; leer, wenn es passt
};

/// Was gerade zu messen ist. Unbekanntes bleibt unbeurteilt.
struct Messung {
    float stimmeDbFs{-120.0f};  ///< Sprachspitze NACH der Eingangsverstaerkung
    float wegDb{-1.0f};         ///< groesste Absenkung der Stufe beim Sprechen
};

QVector<Zeile> eingang(const Messung& m);
QVector<Zeile> pruefe(const StripChain& c, StripChain::Stage s,
                      const Messung& m);

} // namespace Longpath::StripRichtwerte
