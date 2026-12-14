// =================================================================
// src/core/LogbuchAendern.h  (Longpath)
// =================================================================
//
// Einen Kontakt im Logbuch bearbeiten oder loeschen, ohne das
// Logbuch-Fenster (2026-12-12, fuer die App ueber TCI log_detail /
// log_edit / log_delete).
//
// Dieselben Regeln wie LogbookWindow::editSelected und deleteSelected:
// nur ein GEAENDERTES Feld wird uebernommen und in Form gebracht
// (Rufzeichen, Mode, Locator gross; eine Aktivierung mit '/' ist SOTA,
// ohne POTA), die Datei bleibt chronologisch, geschrieben wird ueber
// AdifLog::write (alte Datei bleibt bei einem Fehler unberuehrt).
//
// Gefunden wird ein Kontakt an Datum, Zeit (Sekunde), Rufzeichen, Band
// und Mode -- das, was die App aus log_seite_zeile kennt. Passen zwei
// Datensaetze, wird nichts geaendert: lieber „mehrdeutig" als den
// falschen Kontakt.
//
// Modification history (Longpath):
//   2026-12-12 — Neu (KI-unterstuetzt, Claude Code).
// =================================================================

#pragma once

#include <QHash>
#include <QString>
#include <QVector>

namespace Longpath {

struct LogEntry;

namespace LogbuchAendern {

struct Schluessel {
    QString datum;   ///< yyyyMMdd (UTC)
    QString zeit;    ///< hhmmss (UTC)
    QString ruf;
    QString band;
    QString mode;
};

/// Index des einen passenden Kontakts, -1 wenn keiner, -2 wenn mehrere.
int finde(const QVector<LogEntry>& alle, const Schluessel& s);

/// Die Felder, die der Bearbeiten-Dialog am Mac zeigt, als Name -> Wert:
/// call, utc (yyyyMMddhhmmss), band, mode, submode, rst_s, rst_r, grid,
/// mygrid, myact, theiract, name, qth, country, comment.
QHash<QString, QString> felder(const LogEntry& e);

/// Uebernimmt `neu` (nur die genannten Felder) in `e`. Falsch mit Grund,
/// wenn ein Wert nicht geht (leeres Rufzeichen, unlesbare Zeit,
/// unbekanntes Feld) -- dann ist `e` unveraendert.
bool uebernehmen(LogEntry& e, const QHash<QString, QString>& neu, QString* fehler);

/// Schreibt `alle` chronologisch nach `pfad` (wie LogbookWindow::saveAll).
bool schreiben(const QString& pfad, const QVector<LogEntry>& alle, QString* fehler);

}  // namespace LogbuchAendern
}  // namespace Longpath
