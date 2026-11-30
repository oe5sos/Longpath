// no-port-check: Longpath-eigen, siehe RttyMakros.h.
// =================================================================
// src/core/RttyMakros.cpp  (Longpath)
// =================================================================
// Modification history (Longpath):
//   2026-11-30 — Created in C++20/Qt6 for Longpath by Martin Fischer,
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include "core/RttyMakros.h"

#include "core/AppSettings.h"

#include <QRegularExpression>

namespace Longpath {

namespace {

QString schluessel(int n, const char* feld)
{
    return QStringLiteral("RttyMakro/F%1/%2").arg(n).arg(QLatin1String(feld));
}

} // namespace

QVector<RttyMakro> RttyMakros::vorgaben()
{
    // N1MM, Digital, Run: F1 CQ, F2 Exch, F3 TU, F4 {MYCALL}, F5 His
    // Call, F6 QSO B4, F7 Rpt Exch, F8 Agn. Dahinter die ueblichen
    // Rueckfragen; F11/F12 frei. Jeder Text laesst sich im Fenster
    // aendern (Macros…).
    return {
        {QStringLiteral("CQ"),     QStringLiteral("CQ TEST {MYCALL} {MYCALL} CQ")},
        {QStringLiteral("Exch"),   QStringLiteral("{CALL} {SENTRST} {EXCH} {EXCH} {CALL}")},
        {QStringLiteral("TU"),     QStringLiteral("TU {MYCALL} TEST {LOG}")},
        {QStringLiteral("MyCall"), QStringLiteral("{MYCALL} {MYCALL}")},
        {QStringLiteral("His Call"), QStringLiteral("{CALL}")},
        {QStringLiteral("QSO B4"), QStringLiteral("{CALL} QSO B4 TU {MYCALL} TEST")},
        {QStringLiteral("Rpt Exch"), QStringLiteral("{EXCH} {EXCH} {EXCH}")},
        {QStringLiteral("AGN"),    QStringLiteral("AGN AGN")},
        {QStringLiteral("NR?"),    QStringLiteral("NR? NR?")},
        {QStringLiteral("CALL?"),  QStringLiteral("CALL? CALL?")},
        {QString(),                QString()},
        {QString(),                QString()},
    };
}

RttyMakroErgebnis RttyMakros::ersetze(const QString& text, const RttyMakroWerte& w)
{
    RttyMakroErgebnis e;
    QString s = text;

    // {LOG} merken und entfernen -- es sendet nichts.
    static const QRegularExpression kLog(QStringLiteral("\\{LOG\\}"),
                                         QRegularExpression::CaseInsensitiveOption);
    if (s.contains(kLog)) {
        e.loggen = true;
        s.remove(kLog);
    }
    static const QRegularExpression kTxRx(QStringLiteral("\\{(TX|RX)\\}"),
                                          QRegularExpression::CaseInsensitiveOption);
    s.remove(kTxRx);

    const QString nummer = QStringLiteral("%1").arg(qMax(1, w.nummer), 3, 10, QLatin1Char('0'));
    // Der Exchange darf selbst # tragen („#" oder „15 #") -- zuerst
    // einsetzen, dann die Nummer ueber alles.
    const auto ersetzeFeld = [&s](const char* name, const QString& wert) {
        s.replace(QRegularExpression(QStringLiteral("\\{%1\\}").arg(QLatin1String(name)),
                                     QRegularExpression::CaseInsensitiveOption),
                  wert);
    };
    ersetzeFeld("EXCH", w.exchange);
    ersetzeFeld("MYCALL", w.meinRufzeichen.trimmed());
    ersetzeFeld("CALL", w.rufzeichen.trimmed());
    ersetzeFeld("SENTRST", w.rapport);
    s.replace(QLatin1Char('#'), nummer);

    static const QRegularExpression kLeer(QStringLiteral("\\s+"));
    e.text = s.replace(kLeer, QStringLiteral(" ")).trimmed().toUpper();
    return e;
}

QVector<RttyMakro> RttyMakros::laden()
{
    QVector<RttyMakro> m = vorgaben();
    auto& st = AppSettings::instance();
    for (int i = 0; i < m.size(); ++i) {
        const QString kName = schluessel(i + 1, "Name");
        const QString kText = schluessel(i + 1, "Text");
        if (st.contains(kName)) { m[i].name = st.value(kName).toString(); }
        if (st.contains(kText)) { m[i].text = st.value(kText).toString(); }
    }
    return m;
}

void RttyMakros::speichern(const QVector<RttyMakro>& makros)
{
    auto& st = AppSettings::instance();
    for (int i = 0; i < makros.size() && i < kAnzahl; ++i) {
        st.setValue(schluessel(i + 1, "Name"), makros.at(i).name);
        st.setValue(schluessel(i + 1, "Text"), makros.at(i).text);
    }
}

QString RttyMakros::exchange()
{
    return AppSettings::instance()
        .value(QStringLiteral("RttyMakro/Exchange"), QStringLiteral("#"))
        .toString();
}

void RttyMakros::setzeExchange(const QString& exch)
{
    AppSettings::instance().setValue(QStringLiteral("RttyMakro/Exchange"), exch);
}

} // namespace Longpath
