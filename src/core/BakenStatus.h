#pragma once

// =================================================================
// src/core/BakenStatus.h  (Longpath)
// =================================================================
// no-port-check: Longpath-eigen.
//
// Welche Baken laut NCDXF gerade nicht senden.
// Quelle: https://www.ncdxf.org/beacon/IBPStatus.csv
// (Bakenplan::parseStatus).  Hoechstens zweimal am Tag geholt, dazwischen
// und ohne Netz gilt der zuletzt gemerkte Stand.  Eine Antwort, in der
// nicht die meisten Baken vorkommen (Fehlerseite, halbe Datei), zaehlt
// nicht.
//
// Die Liste ist nur ein Hinweis: eine gehoerte Bake gilt als gehoert,
// auch wenn sie als abgeschaltet gefuehrt wird.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "core/HttpAbruf.h"

#include <QDateTime>
#include <QObject>
#include <QSet>

#include <functional>

namespace Longpath {

class BakenStatus : public QObject {
    Q_OBJECT

public:
    static constexpr qint64 kFrischSek = 12 * 60 * 60;
    static constexpr int kMindestZeilen = 12;   ///< von 18

    /// Ohne `abruf` geht es ueber standardHttpAbruf() (im Pruefmodus
    /// nie ins Netz).
    explicit BakenStatus(HttpAbruf abruf = {}, QObject* parent = nullptr);

    static QUrl quelle();
    void setUhr(std::function<QDateTime()> uhr);

    /// Holt, wenn der gemerkte Stand aelter ist als kFrischSek.
    void holeWennAlt();

    QSet<QString> aus() const { return m_aus; }
    /// Wann zuletzt erfolgreich geholt; ungueltig, wenn noch nie.
    QDateTime stand() const { return m_stand; }

signals:
    void geaendert();

private:
    void uebernimm(const HttpAntwort& antwort);

    HttpAbruf m_abruf;
    std::function<QDateTime()> m_uhr;
    QSet<QString> m_aus;
    QDateTime m_stand;
    bool m_unterwegs{false};
};

} // namespace Longpath
