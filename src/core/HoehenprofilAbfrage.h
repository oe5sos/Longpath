// no-port-check: Longpath-original, no Thetis logic.
#pragma once

// =================================================================
// src/core/HoehenprofilAbfrage.h  (Longpath)
// =================================================================
//
// Das Hoehenprofil eines QSOs ohne Fenster -- fuer die App (TCI
// log_profil). Dieselbe Folge wie HoehenprofilFenster::neuAufbauen /
// rechnen: Gipfel nachschlagen, Enden bestimmen, Hoehen bei OpenTopoData
// holen (HoehenAbruf, mit seinem Zwischenspeicher), Hoehenprofil::rechne.
// Antennenhoehen wie im Fenster gemerkt (ProfileAntenna*), auf Wunsch
// ueberschrieben und dann ebenso gemerkt.
//
// Modification history (Longpath):
//   2026-12-12  AI (Anthropic Claude Code). Original.

#include "core/HoehenDaten.h"
#include "core/Hoehenprofil.h"
#include "core/SotaGipfel.h"
#include "models/LogEntry.h"

#include <QObject>

namespace Longpath {

class HoehenprofilAbfrage : public QObject {
    Q_OBJECT
public:
    struct Fertig {
        Hoehenprofil::Eingabe ein;
        Hoehenprofil::Ergebnis erg;
        QString titel, linksUnten, rechtsUnten, genauigkeit, kurz, text, quelle;
        bool gipfelA{false};
    };

    explicit HoehenprofilAbfrage(QObject* parent = nullptr);

    /// antA/antB < 0: die gemerkten Werte.
    void start(const LogEntry& e, const QString& ersatzLocator, double antA = -1.0, double antB = -1.0);
    HoehenAbruf& abruf() { return m_abruf; }

    static double gemerkteEigene(bool gipfel);
    static double gemerkteGegen();

signals:
    void zwischenstand(const QString& text);
    void fertig(const HoehenprofilAbfrage::Fertig& f);
    void fehlschlag(const QString& text);

private:
    void weiter();
    void rechnenMit(const QVector<double>& hoehen);

    HoehenAbruf m_abruf;
    LogEntry m_entry;
    QString m_ersatz;
    double m_antA{-1.0}, m_antB{-1.0};
    SotaGipfelVerzeichnis::Ende m_a, m_b;
    HoehenAbruf::Weg m_weg;
    QString m_schluessel, m_quelle;
    bool m_wartetGipfel{false};
};

} // namespace Longpath
