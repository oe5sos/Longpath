// no-port-check: Longpath-original, no Thetis logic (Thetis has no
// "spot this station" button of this kind).
//
// =================================================================
// src/core/DxSpotCommand.h  (Longpath)
// =================================================================
//
// ── Eine Station ins DX-Cluster melden (2026-12-10) ─────────────────
//
// Der Betreiber waehlte aus den Vorschlaegen: „die Station, die du
// gerade hoerst, mit einem Klick ins DX-Cluster melden".
//
// Hier steht nur, was ueber die Leitung geht -- ohne Fenster und ohne
// Steckdose, damit es im Pruefstand fahrbar ist:
//
//   DX <Frequenz in kHz, eine Nachkommastelle> <Rufzeichen> <Kommentar>
//
// Die Form verstehen DXSpider, AR-Cluster und CC Cluster.
//
// Ein Spot ist oeffentlich und nicht zurueckzuholen. Deshalb wird hier
// gesiebt: ein Zeilenumbruch im Kommentar waere ein zweiter Befehl an
// den Knoten, und alles ausser druckbarem ASCII kaeme beim Empfaenger
// als Muell an.
// =================================================================

#pragma once

#include <QRegularExpression>
#include <QString>

namespace Longpath::DxSpotCommand {

// Die uebliche Breite der Kommentarspalte einer "DX de"-Zeile.
constexpr int kMaxComment = 30;

// Grossgeschrieben, ohne Rand -- oder leer, wenn es kein Rufzeichen
// sein kann (zu kurz, ohne Ziffer oder Buchstabe, fremde Zeichen).
inline QString cleanCall(const QString& raw)
{
    const QString call = raw.trimmed().toUpper();
    static const QRegularExpression form(
        QStringLiteral("\\A[A-Z0-9]+(/[A-Z0-9]+)*\\z"));
    static const QRegularExpression digit(QStringLiteral("[0-9]"));
    static const QRegularExpression letter(QStringLiteral("[A-Z]"));
    if (call.size() < 3 || call.size() > 15 || !form.match(call).hasMatch()
        || !digit.match(call).hasMatch() || !letter.match(call).hasMatch()) {
        return QString();
    }
    return call;
}

// Nur druckbares ASCII, Umlaute ausgeschrieben, einfache Leerzeichen,
// hoechstens kMaxComment Zeichen.
inline QString cleanComment(const QString& raw)
{
    QString out;
    out.reserve(raw.size());
    for (const QChar c : raw) {
        switch (c.unicode()) {
        case 0x00E4: out += QLatin1String("ae"); break;
        case 0x00F6: out += QLatin1String("oe"); break;
        case 0x00FC: out += QLatin1String("ue"); break;
        case 0x00C4: out += QLatin1String("Ae"); break;
        case 0x00D6: out += QLatin1String("Oe"); break;
        case 0x00DC: out += QLatin1String("Ue"); break;
        case 0x00DF: out += QLatin1String("ss"); break;
        default:
            if (c.unicode() >= 0x20 && c.unicode() <= 0x7E) {
                out += c;
            } else if (c.isSpace()) {
                out += QLatin1Char(' ');
            }
            break;
        }
    }
    return out.simplified().left(kMaxComment).trimmed();
}

// "14025.0" aus 14.025 MHz.
inline QString frequencyKhz(double freqMHz)
{
    return QString::number(freqMHz * 1000.0, 'f', 1);
}

// Die ganze Befehlszeile ohne Zeilenende -- oder leer, wenn Rufzeichen
// oder Frequenz nicht taugen.
inline QString build(double freqMHz, const QString& call, const QString& comment)
{
    const QString c = cleanCall(call);
    // 100 kHz bis 300 GHz: darunter und darueber gibt es kein Amateurband.
    if (c.isEmpty() || !(freqMHz >= 0.1 && freqMHz <= 300000.0)) {
        return QString();
    }
    QString line = QStringLiteral("DX %1 %2").arg(frequencyKhz(freqMHz), c);
    const QString k = cleanComment(comment);
    if (!k.isEmpty()) {
        line += QLatin1Char(' ') + k;
    }
    return line;
}

}  // namespace Longpath::DxSpotCommand
