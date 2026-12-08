// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath-eigen, kein Port. Siehe KiwiHeardLog.h.
//
//   2026-12-06 — Neu angelegt.

#include "core/KiwiHeardLog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

namespace Longpath {

KiwiHeardLog::KiwiHeardLog(const QString& filePath) : m_path(filePath) {}

namespace {
// Staerker: mehr S-Stufen, dann mehr dB ueber S9, dann mehr Abstand.
bool stronger(const KiwiHearMeMeter::Result& r, const KiwiHeardEntry& e)
{
    if (r.sUnits != e.bestSUnits) { return r.sUnits > e.bestSUnits; }
    if (r.overS9Db != e.bestOverS9Db) { return r.overS9Db > e.bestOverS9Db; }
    return r.snrDb > e.bestSnrDb;
}
}

bool KiwiHeardLog::note(const KiwiHeardEntry& who, const KiwiHearMeMeter::Result& r,
                        double frequencyHz, const QDateTime& utc, quint64 txSerial)
{
    if (r.verdict != KiwiHearMeMeter::Verdict::Hears || who.endpoint.isEmpty()) {
        return false;
    }
    const bool known = m_entries.contains(who.endpoint);
    KiwiHeardEntry& e = m_entries[who.endpoint];
    const bool newTx = !m_lastSerial.contains(who.endpoint)
        || m_lastSerial.value(who.endpoint) != txSerial;
    bool changed = false;
    if (!known) {
        e.endpoint = who.endpoint;
        e.firstUtc = utc;
        changed = true;
    }
    // Name und Lage auf den neuesten Stand (ein Profil kann umbenannt sein).
    if (!who.name.isEmpty() && who.name != e.name) { e.name = who.name; changed = true; }
    if (who.km >= 0.0 && who.km != e.km) { e.km = who.km; changed = true; }
    if (who.hasPosition && (!e.hasPosition || who.lat != e.lat || who.lon != e.lon)) {
        e.hasPosition = true;
        e.lat = who.lat;
        e.lon = who.lon;
        changed = true;
    }
    if (newTx) {
        m_lastSerial.insert(who.endpoint, txSerial);
        ++e.count;
        e.lastUtc = utc;
        e.lastFrequencyHz = frequencyHz;
        changed = true;
    }
    // Das erste Mal setzt den Bestwert, danach nur ein staerkeres Urteil.
    if (!known || stronger(r, e)) {
        e.bestSUnits = r.sUnits;
        e.bestOverS9Db = r.overS9Db;
        e.bestSnrDb = r.snrDb;
        changed = true;
    }
    if (changed && !m_path.isEmpty()) { save(); }
    return changed;
}

QVector<KiwiHeardEntry> KiwiHeardLog::entries() const
{
    QVector<KiwiHeardEntry> out;
    out.reserve(m_entries.size());
    for (const KiwiHeardEntry& e : m_entries) { out.append(e); }
    std::sort(out.begin(), out.end(), [](const KiwiHeardEntry& a, const KiwiHeardEntry& b) {
        if (a.lastUtc != b.lastUtc) { return a.lastUtc > b.lastUtc; }
        return a.endpoint < b.endpoint;
    });
    return out;
}

bool KiwiHeardLog::load()
{
    if (m_path.isEmpty()) { return false; }
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly)) { return false; }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) { return false; }
    m_entries.clear();
    for (const QJsonValue& v : doc.object().value(QStringLiteral("kiwis")).toArray()) {
        const QJsonObject o = v.toObject();
        KiwiHeardEntry e;
        e.endpoint = o.value(QStringLiteral("endpoint")).toString();
        if (e.endpoint.isEmpty()) { continue; }
        e.name = o.value(QStringLiteral("name")).toString();
        e.km = o.value(QStringLiteral("km")).toDouble(-1.0);
        e.hasPosition = o.contains(QStringLiteral("lat")) && o.contains(QStringLiteral("lon"));
        e.lat = o.value(QStringLiteral("lat")).toDouble();
        e.lon = o.value(QStringLiteral("lon")).toDouble();
        e.firstUtc = QDateTime::fromString(o.value(QStringLiteral("first")).toString(), Qt::ISODate);
        e.lastUtc = QDateTime::fromString(o.value(QStringLiteral("last")).toString(), Qt::ISODate);
        e.count = o.value(QStringLiteral("count")).toInt();
        e.bestSUnits = o.value(QStringLiteral("bestS")).toInt();
        e.bestOverS9Db = o.value(QStringLiteral("bestOverS9")).toInt();
        e.bestSnrDb = o.value(QStringLiteral("bestSnrDb")).toDouble();
        e.lastFrequencyHz = o.value(QStringLiteral("lastHz")).toDouble();
        m_entries.insert(e.endpoint, e);
    }
    return true;
}

bool KiwiHeardLog::save() const
{
    if (m_path.isEmpty()) { return false; }
    QJsonArray arr;
    for (const KiwiHeardEntry& e : entries()) {
        QJsonObject o;
        o.insert(QStringLiteral("endpoint"), e.endpoint);
        o.insert(QStringLiteral("name"), e.name);
        if (e.km >= 0.0) { o.insert(QStringLiteral("km"), e.km); }
        if (e.hasPosition) {
            o.insert(QStringLiteral("lat"), e.lat);
            o.insert(QStringLiteral("lon"), e.lon);
        }
        o.insert(QStringLiteral("first"), e.firstUtc.toUTC().toString(Qt::ISODate));
        o.insert(QStringLiteral("last"), e.lastUtc.toUTC().toString(Qt::ISODate));
        o.insert(QStringLiteral("count"), e.count);
        o.insert(QStringLiteral("bestS"), e.bestSUnits);
        o.insert(QStringLiteral("bestOverS9"), e.bestOverS9Db);
        o.insert(QStringLiteral("bestSnrDb"), e.bestSnrDb);
        o.insert(QStringLiteral("lastHz"), e.lastFrequencyHz);
        arr.append(o);
    }
    QJsonObject root;
    root.insert(QStringLiteral("kiwis"), arr);
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QSaveFile f(m_path);
    if (!f.open(QIODevice::WriteOnly)) { return false; }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return f.commit();
}

} // namespace Longpath
