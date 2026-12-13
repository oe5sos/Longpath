// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - WsprDecoder: WSPR-Empfang (nur Dekodieren).
//
// Haelle um den vendored wsprd (third_party/wspr, Herkunft und Lizenz:
// third_party/wspr/WSPR-PROVENANCE.md). Longpath-eigen, kein Port.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.
//                 Betreiber: „was wäre im Bereich digitale
//                 Betriebsarten noch wichtig und sinnvoll" -> WSPR.

#pragma once

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVector>

#include <atomic>

class QThread;

namespace Longpath {

/// Ein gefundenes WSPR-Signal.
struct WsprSpot {
    QDateTime slotStart;        ///< UTC, gerade Minute
    double    freqMhz{0.0};     ///< absolut (Dial + Ton)
    float     snrDb{0.0f};      ///< dB in 2500 Hz
    float     dtSec{0.0f};
    int       driftHz{0};
    QString   message;          ///< wie von wsprd: "OE5SOS JN77 30"
    QString   call;             ///< ohne <> bei gehashten Rufzeichen
    QString   locator;          ///< 4 oder 6 Stellen, leer bei Typ 2
    int       powerDbm{-1};     ///< -1 = nicht lesbar
};

/// Die Nachricht in Rufzeichen, Locator und Leistung zerlegen. Statisch
/// und ohne Dekoder -- der Pruefstand braucht weder Faden noch Datei.
WsprSpot wsprSpotAusNachricht(const QString& nachricht);

/// Die Meldung EINES Funds an wsprnet.org, als Adresse fuer ein GET -- so
/// wie WSJT-X sie schickt (function=wspr, mode=2). Leer, wenn sie nicht
/// gemeldet werden darf: ohne eigenes Rufzeichen oder Locator, oder wenn
/// das gehoerte Rufzeichen nur als Hash bekannt ist ("<...>").
QUrl wsprNetMeldung(const WsprSpot& fund, double dialMhz,
                    const QString& eigenesRufzeichen,
                    const QString& eigenerLocator,
                    const QString& fassung, const QUrl& ziel);

class WsprDecoder : public QObject {
    Q_OBJECT
public:
    explicit WsprDecoder(QObject* parent = nullptr);
    ~WsprDecoder() override;

    /// Ist der Dekoder in dieser Fassung gebaut? (Nicht unter MSVC --
    /// WSPR-PROVENANCE.md, Abschnitt Windows.)
    static bool available();

    /// Samples je Fenster, wie zeus_wspr.h: 114 s bei 12 kHz.
    static constexpr int kSampleRate  = 12000;
    static constexpr int kSlotSamples = 114 * 12000;

    /// Wo hashtable.txt liegt. Vorgabe: <AppData>/wspr. Windows verlangt
    /// einen ASCII-Pfad (die Huelle sagt es).
    void    setDataDir(const QString& pfad);
    QString dataDir() const { return m_dataDir; }

    /// wsprd -d: tiefere Suche, langsamer.
    void setDeep(bool tief) { m_deep = tief; }

    /// Laeuft gerade ein Fenster? Ein zweites wird nicht eingereiht --
    /// alle zwei Minuten kommt ohnehin ein neues.
    bool busy() const { return m_beschaeftigt.load(); }

    /// Ein Fenster zur Auswertung geben. `slot` sind 12-kHz-Proben ab
    /// der geraden Minute. Liefert false, wenn der Dekoder fehlt oder
    /// noch rechnet (dann kommt kein Signal).
    bool decode(const QVector<float>& slot, double dialMhz,
                const QDateTime& slotStartUtc);

signals:
    void decoded(const QDateTime& slotStart, const QVector<Longpath::WsprSpot>& funde);
    void failed(const QDateTime& slotStart, const QString& grund);

private:
    class Arbeiter;
    QThread*  m_faden{nullptr};
    Arbeiter* m_arbeiter{nullptr};
    QString   m_dataDir;
    bool      m_deep{false};
    std::atomic<bool> m_beschaeftigt{false};
};

} // namespace Longpath

Q_DECLARE_METATYPE(Longpath::WsprSpot)
Q_DECLARE_METATYPE(QVector<Longpath::WsprSpot>)
