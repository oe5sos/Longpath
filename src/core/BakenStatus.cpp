// =================================================================
// src/core/BakenStatus.cpp  (Longpath)
// =================================================================
// no-port-check: Longpath-eigen. Beschreibung: BakenStatus.h.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "core/BakenStatus.h"

#include "core/AppSettings.h"
#include "core/Bakenplan.h"

#include <QPointer>
#include <QStringList>
#include <QTimeZone>

namespace Longpath {

namespace {

const QString kSchluesselAus = QStringLiteral("BakenAus");
const QString kSchluesselStand = QStringLiteral("BakenAusStand");

} // namespace

BakenStatus::BakenStatus(HttpAbruf abruf, QObject* parent)
    : QObject(parent), m_abruf(std::move(abruf)),
      m_uhr([] { return QDateTime::currentDateTimeUtc(); })
{
    if (!m_abruf) {
        m_abruf = standardHttpAbruf(this, QStringLiteral("Longpath"));
    }
    const AppSettings& s = AppSettings::instance();
    const QStringList gemerkt = s.value(kSchluesselAus, QString()).toString()
                                    .split(QLatin1Char(','), Qt::SkipEmptyParts);
    m_aus = QSet<QString>(gemerkt.begin(), gemerkt.end());
    m_stand = QDateTime::fromString(
        s.value(kSchluesselStand, QString()).toString(), Qt::ISODate);
}

QUrl BakenStatus::quelle()
{
    return QUrl(QStringLiteral("https://www.ncdxf.org/beacon/IBPStatus.csv"));
}

void BakenStatus::setUhr(std::function<QDateTime()> uhr)
{
    m_uhr = std::move(uhr);
}

void BakenStatus::holeWennAlt()
{
    if (m_unterwegs) { return; }
    if (m_stand.isValid()) {
        const qint64 alter = m_stand.secsTo(m_uhr());
        if (alter >= 0 && alter < kFrischSek) { return; }
    }
    m_unterwegs = true;
    const QPointer<BakenStatus> selbst(this);
    m_abruf(quelle(), [selbst](const HttpAntwort& antwort) {
        if (selbst) { selbst->uebernimm(antwort); }
    });
}

void BakenStatus::uebernimm(const HttpAntwort& antwort)
{
    m_unterwegs = false;
    if (!antwort.netzFehler.isEmpty() || antwort.status != 200) { return; }
    const QHash<QString, Bakenplan::Betrieb> liste =
        Bakenplan::parseStatus(antwort.body);
    if (liste.size() < kMindestZeilen) { return; }

    QSet<QString> aus;
    for (auto it = liste.cbegin(); it != liste.cend(); ++it) {
        if (it.value().aus) { aus.insert(it.key()); }
    }
    m_stand = m_uhr();
    QStringList sortiert(aus.cbegin(), aus.cend());
    sortiert.sort();
    AppSettings& s = AppSettings::instance();
    s.setValue(kSchluesselAus, sortiert.join(QLatin1Char(',')));
    s.setValue(kSchluesselStand, m_stand.toString(Qt::ISODate));
    if (aus != m_aus) {
        m_aus = aus;
        emit geaendert();
    }
}

} // namespace Longpath
