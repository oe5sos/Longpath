// =================================================================
// src/core/BakenAnsicht.cpp  (Longpath)
// =================================================================
// no-port-check: Longpath-eigen. Beschreibung: BakenAnsicht.h.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "core/BakenAnsicht.h"

#include "core/Bakenmonitor.h"
#include "core/Maidenhead.h"

#include <algorithm>
#include <numeric>

namespace Longpath::Bakenansicht {

namespace {

int rang(Zustand z)
{
    switch (z) {
        case Zustand::Gehoert: return 0;
        case Zustand::Nichts:  return 1;
        case Zustand::Offen:   return 2;
        case Zustand::Aus:     return 3;
    }
    return 3;
}

} // namespace

QVector<Zeile> baue(const Bakenmonitor& monitor, const QString& eigenerLocator,
                    const QSet<QString>& abgeschaltet, qint64 jetztMs)
{
    const bool mitOrt = isValidGridSquare(eigenerLocator);
    const int hoerBand = monitor.band();
    const int sendet = monitor.bakeJetzt();

    QVector<Zeile> zeilen;
    zeilen.reserve(Bakenplan::kBaken);
    for (int i = 0; i < Bakenplan::kBaken; ++i) {
        const Bakenplan::Bake& bake = Bakenplan::baken()[static_cast<size_t>(i)];
        Zeile z;
        z.bake = i;
        z.call = bake.call;
        z.ort = bake.ort;
        z.aus = abgeschaltet.contains(z.call);
        if (mitOrt) {
            const QString locator = bake.locator;
            z.peilung = calculateBearingInDegrees(eigenerLocator, locator);
            z.km = calculateDistanceKm(eigenerLocator, locator);
        }
        for (int b = 0; b < Bakenplan::kBaender; ++b) {
            Feld& f = z.band[static_cast<size_t>(b)];
            f.jetzt = b == hoerBand && i == sendet;
            const Bakenmonitor::Messung* m = monitor.letzte(i, b);
            const bool gemessen =
                m && m->ergebnis.befund != Bakenmessung::Befund::OhneDaten;
            if (gemessen) {
                f.alterMs = std::max<qint64>(0, jetztMs - m->slotBeginnMs);
            }
            if (gemessen && m->ergebnis.befund == Bakenmessung::Befund::Gehoert) {
                f.zustand = Zustand::Gehoert;
                f.striche = m->ergebnis.striche;
                f.snrDb = m->ergebnis.snrDb;
            } else if (z.aus) {
                f.zustand = Zustand::Aus;
            } else {
                f.zustand = gemessen ? Zustand::Nichts : Zustand::Offen;
            }
        }
        zeilen.append(z);
    }
    return zeilen;
}

QVector<int> nachStaerke(const QVector<Zeile>& zeilen, int band)
{
    QVector<int> reihe(zeilen.size());
    std::iota(reihe.begin(), reihe.end(), 0);
    if (band < 0 || band >= Bakenplan::kBaender) { return reihe; }
    std::stable_sort(reihe.begin(), reihe.end(), [&](int a, int b) {
        const Feld& fa = zeilen.at(a).band[static_cast<size_t>(band)];
        const Feld& fb = zeilen.at(b).band[static_cast<size_t>(band)];
        if (rang(fa.zustand) != rang(fb.zustand)) {
            return rang(fa.zustand) < rang(fb.zustand);
        }
        if (fa.zustand != Zustand::Gehoert) { return false; }
        if (fa.striche != fb.striche) { return fa.striche > fb.striche; }
        return fa.snrDb > fb.snrDb;
    });
    return reihe;
}

} // namespace Longpath::Bakenansicht
