// no-port-check: Longpath-eigen. Die Belegung folgt der Bedienung von
// N1MM Logger+ (Digital, Run), wie sie dessen Handbuch beschreibt --
// eine Konvention, kein Quelltext von dort.
// =================================================================
// src/core/RttyMakros.h  (Longpath)
// =================================================================
//
// Die zwoelf F-Tasten-Texte des RTTY-Fensters und ihre Platzhalter.
//
// Betreiber 2026-11-30: „Makros F1–F12 im RTTY-Applet wie bei N1MM".
// N1MM ist sein Massstab (siehe Contestprogramm), also dieselben
// Platzhalter und dieselbe Reihenfolge: F1 CQ, F2 Exchange, F3 TU,
// F4 eigenes Rufzeichen, F5 sein Rufzeichen, F6 QSO B4, F7 Exchange
// wiederholen, F8 AGN -- F9 bis F12 frei bzw. Rueckfragen.
//
// Platzhalter (wie N1MM, Gross-/Kleinschreibung egal):
//   {MYCALL}   eigenes Rufzeichen (Stationsdaten)
//   {CALL}     Rufzeichen im Call-Feld des Fensters
//   {EXCH}     eigener Exchange (Einstellung, Vorgabe „#")
//   #          laufende Nummer, dreistellig
//   {SENTRST}  gesendeter Rapport, in RTTY 599
//   {LOG}      den Kontakt loggen (sendet nichts)
//   {TX} {RX}  ohne Bedeutung hier -- das Fenster tastet selbst,
//              Texte aus N1MM duerfen sie aber enthalten
//
// Rein und ohne Fenster: so laesst sich die Ersetzung pruefen, ohne
// irgendetwas zu tasten.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-30 — Created in C++20/Qt6 for Longpath by Martin Fischer,
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#pragma once

#include <QString>
#include <QVector>

namespace Longpath {

struct RttyMakro {
    QString name;   // Beschriftung der Taste („CQ", „Exch", …)
    QString text;   // was gesendet wird, mit Platzhaltern
};

struct RttyMakroWerte {
    QString meinRufzeichen;
    QString rufzeichen;       // aus dem Call-Feld
    QString exchange;         // eigener Exchange, darf # enthalten
    int     nummer{1};        // laufende Nummer fuer #
    QString rapport{QStringLiteral("599")};
};

struct RttyMakroErgebnis {
    QString text;             // fertig zum Senden, ohne {LOG}/{TX}/{RX}
    bool    loggen{false};    // {LOG} kam vor
};

class RttyMakros {
public:
    static constexpr int kAnzahl = 12;

    /// Die Vorgabe -- N1MM-Reihenfolge (Digital, Run).
    static QVector<RttyMakro> vorgaben();

    /// Platzhalter ersetzen. Mehrfache Leerzeichen werden zu einem; ein
    /// leerer Platzhalter (kein Rufzeichen im Feld) hinterlaesst keine
    /// Luecke. Der Text wird in Baudot-Grossbuchstaben gegeben.
    static RttyMakroErgebnis ersetze(const QString& text, const RttyMakroWerte& w);

    /// Aus den Einstellungen (AppSettings, `RttyMakro/F<n>/Name|Text`),
    /// fehlende Eintraege aus der Vorgabe.
    static QVector<RttyMakro> laden();
    static void speichern(const QVector<RttyMakro>& makros);

    /// Der eigene Exchange (`RttyMakro/Exchange`, Vorgabe „#").
    static QString exchange();
    static void setzeExchange(const QString& exch);
};

} // namespace Longpath
