// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath-eigen, kein Port. "Wo werde ich gehoert".
//
//   2026-12-06 — Neu angelegt.
//
// Betreiber 2026-12-06: "vielleicht solle man die kiwis auch vermerken, wo
// man empfangen worden ist!" -- vorher war das Urteil "hoert mich" mit dem
// Schliessen des Kiwi weg, und ein Kiwi, der einmal funktioniert hatte
// (Feuerkogel), war nicht wiederzufinden.
//
// Dieses Verzeichnis merkt sich je Kiwi (Endpunkt host:port) Name, Lage,
// Entfernung, erstes und letztes Mal, wie oft und den staerksten Empfang.
// Je Sendung zaehlt ein Kiwi einmal; ein spaeteres staerkeres Urteil
// derselben Sendung hebt nur den Bestwert. Die Datei ist JSON neben den
// Einstellungen und enthaelt keine Zugangsdaten.

#pragma once

#include "core/KiwiOwnSignal.h"

#include <QDateTime>
#include <QHash>
#include <QString>
#include <QVector>

namespace Longpath {

struct KiwiHeardEntry {
    QString endpoint;           // host:port, der Schluessel
    QString name;
    double km{-1.0};
    double lat{0.0};
    double lon{0.0};
    bool hasPosition{false};
    QDateTime firstUtc;
    QDateTime lastUtc;
    int count{0};               // Sendungen, bei denen er mich hoerte
    int bestSUnits{0};
    int bestOverS9Db{0};
    double bestSnrDb{0.0};
    double lastFrequencyHz{0.0};
};

class KiwiHeardLog {
public:
    explicit KiwiHeardLog(const QString& filePath = QString());

    // Ein Urteil zu einer Sendung (txSerial zaehlt die Sendungen). Nur
    // Verdict::Hears wird vermerkt. true, wenn sich etwas geaendert hat
    // (dann ist auch gespeichert, sofern ein Dateipfad gesetzt ist).
    bool note(const KiwiHeardEntry& who, const KiwiHearMeMeter::Result& r,
              double frequencyHz, const QDateTime& utc, quint64 txSerial);

    // Neueste zuerst.
    QVector<KiwiHeardEntry> entries() const;
    int size() const { return m_entries.size(); }
    bool contains(const QString& endpoint) const { return m_entries.contains(endpoint); }
    KiwiHeardEntry entry(const QString& endpoint) const { return m_entries.value(endpoint); }

    bool load();
    bool save() const;
    QString filePath() const { return m_path; }

private:
    QString m_path;
    QHash<QString, KiwiHeardEntry> m_entries;
    QHash<QString, quint64> m_lastSerial;   // nur im Speicher
};

} // namespace Longpath
