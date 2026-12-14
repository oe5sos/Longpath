#pragma once

// =================================================================
// src/core/BakenAnsicht.h  (Longpath)
// =================================================================
// no-port-check: Longpath-eigen.
//
// Was eine Anzeige des Bakenmonitors braucht, ohne Anzeige: je Bake und
// Band der Zustand, dazu Peilung und Entfernung vom eigenen Locator.
// Karte, Tabelle und Applet lesen alle dasselbe.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "core/Bakenplan.h"

#include <QSet>
#include <QString>
#include <QVector>

#include <array>

namespace Longpath {

class Bakenmonitor;

namespace Bakenansicht {

enum class Zustand {
    Offen,    ///< noch nicht gemessen
    Gehoert,
    Nichts,   ///< gemessen, nicht zu hoeren
    Aus       ///< laut NCDXF abgeschaltet und nicht gehoert
};

struct Feld {
    Zustand zustand{Zustand::Offen};
    int     striche{0};      ///< 1..4: 100 / 10 / 1 / 0,1 W
    float   snrDb{0.0f};     ///< nur bei Gehoert
    qint64  alterMs{-1};     ///< seit Beginn des gemessenen Slots, -1 = nie
    bool    jetzt{false};    ///< sendet gerade auf dem Band, das gehoert wird
};

struct Zeile {
    int     bake{0};
    QString call;
    QString ort;
    bool    aus{false};       ///< laut Liste
    double  peilung{-1.0};    ///< Grad, -1 ohne eigenen Locator
    double  km{-1.0};
    std::array<Feld, Bakenplan::kBaender> band;
};

/// Alle 18 Baken in der Reihenfolge des Sendeplans.
QVector<Zeile> baue(const Bakenmonitor& monitor, const QString& eigenerLocator,
                    const QSet<QString>& abgeschaltet, qint64 jetztMs);

/// Reihenfolge fuer eine Liste eines Bandes: gehoerte zuerst (mehr Striche,
/// dann staerker), dann nicht gehoerte, offene, abgeschaltete.
QVector<int> nachStaerke(const QVector<Zeile>& zeilen, int band);

} // namespace Bakenansicht
} // namespace Longpath
