#pragma once

// SPDX-License-Identifier: GPL-3.0-or-later
//
// =================================================================
// src/asr/RufzeichenLeser.h  (Longpath)
// =================================================================
//
// Ported from SparkGap (https://github.com/hotairfred/SparkGap), GPL-3.0:
//   voice/voice_spot.py at 561e1373e (2026-11-14)
//     — tokens(), unit(), units(), calls_in(): aus dem Text einer
//       Whisper-Mitschrift die buchstabierten Rufzeichen lesen
//       (NATO-Alphabet, die ueblichen Ersatzwoerter, Ziffernwoerter,
//       "portable"/"stroke"-Zusaetze);
//     — runner_hits() in der strengen Fassung (STRICT), asks_for_call(),
//       copies_needed() und das Zusammenzaehlen der Lesungen (POOL_KHZ,
//       POOL_S): wer ruft CQ, wer ist nur Anrufer, und ab wie vielen
//       sauberen Lesungen wird ein Rufzeichen gemeldet.
//
// SparkGap traegt keine Lizenzkoepfe je Datei; die Lizenz ist die
// GPL-3.0 in der LICENSE-Datei des Projekts (am 2026-12-02 gelesen).
// Longpath steht ebenfalls unter GPLv3. Herkunftsblatt:
// docs/attribution/SPARKGAP-PROVENANCE.md.
//
// ── Was das hier ist ────────────────────────────────────────────────
//
// Stufe 1 von zweien: die Regeln laufen auf der Mitschrift der EINEN
// Frequenz, die der Betreiber gerade hoert (AsrService). Es gibt keine
// Bandsuche und keinen IQ-Strom — die kaemen in Stufe 2.
//
// Zwei Ausgaben je Durchgang:
//   * gehoert — jedes gelesene Rufzeichen mit seiner Rolle (CQ-Rufer,
//     Anrufer, offen). Das ist die "Kontrolle neben dem Callfeld", die
//     der Betreiber am 2026-11-11 wollte. Longpath-eigen: SparkGap
//     wirft die Anrufer weg, weil ein Skimmer nur den Rufer meldet; wer
//     selbst CQ ruft, will aber genau die Anrufer lesen.
//   * spots — der CQ-Rufer, sobald er oft genug sauber gelesen wurde.
//
// ── Was NICHT uebernommen ist ───────────────────────────────────────
//
//   * Wortwahrscheinlichkeiten (WORD_MIN, unsure()): Longpaths Erkenner
//     gibt je Durchgang nur eine Zuversicht zurueck (IAsrBackend).
//   * outvoted()/variant(), dominant(), caller_on_owned(), same_spot()
//     ueber mehrere Traeger: das sind Regeln fuer ein ganzes Band.
//   * die FCC-Liste (fcc_calls.py): ohne sie braucht ein US-Rufzeichen
//     wie bei SparkGap zwei Lesungen, auch wenn es nicht in der
//     MASTER.SCP steht.
//
// Wissen (MASTER.SCP) kommt nur NACH der Erkennung dazu, nie als
// Vorgabe an den Erkenner — am 2026-11-11 gemessen: ein Rufzeichen in
// der Vorgabe "hoert" das Modell danach in jedem vierzehnten Abschnitt.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-02 — Portiert von Martin Fischer, KI-gestuetzt ueber
//                Anthropic Claude. Python → C++/Qt, zeilengetreu wo
//                moeglich; Abweichungen stehen oben und an der Stelle.
// =================================================================

#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Longpath {
namespace RufzeichenLeser {

/// Der Text eines Durchgangs in Kleinbuchstaben-Woertern, wie
/// voice_spot.py tokens(): "x-ray" → "xray", "seek you" / "c q" → "cq",
/// "CQ20" → "cq 20", alles ausser a-z 0-9 / ' wird zur Trennstelle.
QStringList tokens(const QString& text);

/// Ein gelesenes Rufzeichen und die Woerter, aus denen es stammt.
struct Fund {
    QString call;     ///< z. B. "WF8Z" oder "OE5SOS/6"
    int     first{0}; ///< erstes Wort (Index in tokens())
    int     last{0};  ///< letztes Wort
};

/// Jede rufzeichenfoermige Folge buchstabierter Woerter — voice_spot.py
/// calls_in().
QVector<Fund> callsIn(const QStringList& toks);

/// Fragt der Text nach einem Rufzeichen ("again?", "your call?") —
/// voice_spot.py asks_for_call(). Der naechste Durchgang ist dann ein
/// Anrufer, der sein eigenes Rufzeichen sagt.
bool asksForCall(const QString& text);

/// MASTER.SCP lesen: ein Rufzeichen je Zeile, Zeilen mit # oder ! sind
/// Kommentar. Eine fehlende Datei gibt eine leere Menge.
QSet<QString> ladeScp(const QString& pfad);

/// Der Zustand ueber die Durchgaenge einer Frequenz.
class Mitschrift
{
public:
    // From SparkGap voice/voice_spot.py [@561e1373e]
    static constexpr double kMinLogprob   = -0.8;   ///< MIN_LOGPROB
    static constexpr double kFensterS     = 30.0;   ///< CQ/QRZ in den letzten 30 s
    static constexpr double kPoolKhz      = 0.5;    ///< POOL_KHZ
    static constexpr double kPoolS        = 600.0;  ///< POOL_S
    static constexpr int    kUnbekanntN   = 3;      ///< UNKNOWN_COPIES

    struct Gehoert {
        QString call;
        bool cqRufer{false};  ///< zaehlt als Lesung des CQ-Rufers
        bool anrufer{false};  ///< bekommt einen Rapport, antwortet auf eine Rueckfrage, …
        bool bekannt{false};  ///< steht in der MASTER.SCP
        int  lesungen{0};     ///< saubere Rufer-Lesungen bisher (nur bei cqRufer)
    };

    struct Ergebnis {
        bool verworfen{false};      ///< der Erkenner zweifelte selbst (kMinLogprob)
        QVector<Gehoert> gehoert;   ///< in der Reihenfolge des Textes
        QStringList spots;          ///< jetzt zu melden (je Rufzeichen einmal)
    };

    /// Die bekannten Rufzeichen (MASTER.SCP). Leer heisst: jedes
    /// Nicht-US-Rufzeichen braucht drei Lesungen statt zwei.
    void setBekannte(const QSet<QString>& calls) { m_bekannt = calls; }
    int  bekannteAnzahl() const { return static_cast<int>(m_bekannt.size()); }

    /// Ein Durchgang: Zeit in Sekunden (beliebiger Nullpunkt, aber
    /// fortlaufend), der Text, die Zuversicht des Erkenners 0..1
    /// (= exp(avg_logprob), siehe RemoteAsrBackend) und die Frequenz.
    Ergebnis feed(double tSek, const QString& text, float zuversicht, double khz);

    /// Alles vergessen — bei einem Bandwechsel oder beim Ausschalten.
    void reset();

    /// Wie viele saubere Lesungen ein Rufzeichen braucht —
    /// voice_spot.py copies_needed() ohne FCC-Liste.
    int lesungenNoetig(const QString& base) const;

private:
    struct Gruppe {
        QString base;
        QString call;
        double  khz{0.0};
        double  zuletzt{0.0};
        int     n{0};
        bool    gemeldet{false};
    };

    QSet<QString> m_bekannt;
    QVector<QPair<double, QStringList>> m_fenster;   ///< (Zeit, Woerter) der letzten 30 s
    QVector<Gruppe> m_gruppen;
    bool m_gefragt{false};
};

}  // namespace RufzeichenLeser
}  // namespace Longpath
