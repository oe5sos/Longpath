// =================================================================
// src/core/LogbuchAendern.cpp  (Longpath)
// =================================================================
//
// Siehe LogbuchAendern.h.
//
// Modification history (Longpath):
//   2026-12-12 — Neu (KI-unterstuetzt, Claude Code).
// =================================================================

#include "core/LogbuchAendern.h"

#include "core/AdifLog.h"
#include "models/LogEntry.h"

#include <QTimeZone>

#include <algorithm>

namespace Longpath::LogbuchAendern {

int finde(const QVector<LogEntry>& alle, const Schluessel& s)
{
    int treffer = -1;
    for (int i = 0; i < alle.size(); ++i) {
        const LogEntry& e = alle.at(i);
        const QDateTime u = e.timeOn.toUTC();
        const QString d = u.isValid() ? u.toString(QStringLiteral("yyyyMMdd")) : QString();
        const QString z = u.isValid() ? u.toString(QStringLiteral("hhmmss")) : QString();
        if (d != s.datum || z != s.zeit) { continue; }
        if (e.call.compare(s.ruf, Qt::CaseInsensitive) != 0) { continue; }
        if (e.band.compare(s.band, Qt::CaseInsensitive) != 0) { continue; }
        if (e.mode.compare(s.mode, Qt::CaseInsensitive) != 0) { continue; }
        if (treffer >= 0) { return -2; }
        treffer = i;
    }
    return treffer;
}

QHash<QString, QString> felder(const LogEntry& e)
{
    const QDateTime u = e.timeOn.toUTC();
    return {
        {QStringLiteral("call"),     e.call},
        {QStringLiteral("utc"),      u.isValid() ? u.toString(QStringLiteral("yyyyMMddhhmmss")) : QString()},
        {QStringLiteral("band"),     e.band},
        {QStringLiteral("mode"),     e.mode},
        {QStringLiteral("submode"),  e.submode},
        {QStringLiteral("rst_s"),    e.rstSent},
        {QStringLiteral("rst_r"),    e.rstRcvd},
        {QStringLiteral("grid"),     e.gridSquare},
        {QStringLiteral("mygrid"),   e.myGridSquare},
        {QStringLiteral("myact"),    e.mySotaRef.isEmpty() ? e.myPotaRef : e.mySotaRef},
        {QStringLiteral("theiract"), e.sotaRef.isEmpty() ? e.potaRef : e.sotaRef},
        {QStringLiteral("name"),     e.name},
        {QStringLiteral("qth"),      e.qth},
        {QStringLiteral("country"),  e.country},
        {QStringLiteral("comment"),  e.comment},
    };
}

bool uebernehmen(LogEntry& e, const QHash<QString, QString>& neu, QString* fehler)
{
    const auto nein = [fehler](const QString& grund) {
        if (fehler) { *fehler = grund; }
        return false;
    };
    const QHash<QString, QString> bekannt = felder(e);
    for (auto it = neu.cbegin(); it != neu.cend(); ++it) {
        if (!bekannt.contains(it.key())) { return nein(QStringLiteral("unbekanntes Feld %1").arg(it.key())); }
    }
    LogEntry x = e;
    // Wie editSelected: nur, was sich vom Gezeigten unterscheidet.
    const auto geaendert = [&](const QString& k) {
        return neu.contains(k) && neu.value(k) != bekannt.value(k);
    };
    const auto wert = [&](const QString& k) { return neu.value(k).trimmed(); };

    if (geaendert(QStringLiteral("call"))) {
        if (wert(QStringLiteral("call")).isEmpty()) { return nein(QStringLiteral("A contact needs a callsign.")); }
        x.call = wert(QStringLiteral("call")).toUpper();
    }
    if (geaendert(QStringLiteral("utc"))) {
        QDateTime t = QDateTime::fromString(wert(QStringLiteral("utc")), QStringLiteral("yyyyMMddhhmmss"));
        if (!t.isValid()) { return nein(QStringLiteral("Zeit unlesbar")); }
        t.setTimeZone(QTimeZone::UTC);
        x.timeOn = t;
    }
    if (geaendert(QStringLiteral("band")))    { x.band = wert(QStringLiteral("band")); }
    if (geaendert(QStringLiteral("mode")))    { x.mode = wert(QStringLiteral("mode")).toUpper(); }
    if (geaendert(QStringLiteral("submode"))) { x.submode = wert(QStringLiteral("submode")).toUpper(); }
    if (geaendert(QStringLiteral("rst_s")))   { x.rstSent = wert(QStringLiteral("rst_s")); }
    if (geaendert(QStringLiteral("rst_r")))   { x.rstRcvd = wert(QStringLiteral("rst_r")); }
    if (geaendert(QStringLiteral("grid")))    { x.gridSquare = wert(QStringLiteral("grid")).toUpper(); }
    if (geaendert(QStringLiteral("mygrid")))  { x.myGridSquare = wert(QStringLiteral("mygrid")).toUpper(); }
    if (geaendert(QStringLiteral("myact"))) {
        x.mySotaRef.clear();
        x.myPotaRef.clear();
        const QString m = wert(QStringLiteral("myact")).toUpper();
        if (!m.isEmpty()) { (m.contains(QLatin1Char('/')) ? x.mySotaRef : x.myPotaRef) = m; }
    }
    if (geaendert(QStringLiteral("theiract"))) {
        x.sotaRef.clear();
        x.potaRef.clear();
        const QString t = wert(QStringLiteral("theiract")).toUpper();
        if (!t.isEmpty()) { (t.contains(QLatin1Char('/')) ? x.sotaRef : x.potaRef) = t; }
    }
    if (geaendert(QStringLiteral("name")))    { x.name = wert(QStringLiteral("name")); }
    if (geaendert(QStringLiteral("qth")))     { x.qth = wert(QStringLiteral("qth")); }
    if (geaendert(QStringLiteral("country"))) { x.country = wert(QStringLiteral("country")); }
    if (geaendert(QStringLiteral("comment"))) { x.comment = wert(QStringLiteral("comment")); }
    e = x;
    return true;
}

bool schreiben(const QString& pfad, const QVector<LogEntry>& alle, QString* fehler)
{
    // Wie LogbookWindow::saveAll: die Datei bleibt chronologisch.
    QVector<LogEntry> chrono = alle;
    std::stable_sort(chrono.begin(), chrono.end(), [](const LogEntry& a, const LogEntry& b) {
        if (a.timeOn.isValid() != b.timeOn.isValid()) { return b.timeOn.isValid(); }
        return a.timeOn < b.timeOn;
    });
    return AdifLog::write(pfad, chrono, fehler);
}

}  // namespace Longpath::LogbuchAendern
