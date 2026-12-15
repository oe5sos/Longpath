// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - WsprDecoder. Siehe WsprDecoder.h.

#include "core/WsprDecoder.h"

#include <QDir>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>
#include <QUrlQuery>

#ifdef LONGPATH_HAS_WSPR
extern "C" {
#include "zeus_wspr.h"
}
#endif

Q_LOGGING_CATEGORY(lcWspr, "longpath.wspr", QtInfoMsg)

namespace Longpath {

namespace {
constexpr int kMaxFunde = 64;
// Der Dekoder legt rund 0,8 MB auf den Stack; macOS gibt Nebenfaeden
// nur 512 KB (WSPR-PROVENANCE.md, "Wie es laeuft").
constexpr int kStapelBytes = 16 * 1024 * 1024;

bool istLocator(const QString& s)
{
    static const QRegularExpression re(
        QStringLiteral("^[A-R]{2}[0-9]{2}([A-X]{2})?$"),
        QRegularExpression::CaseInsensitiveOption);
    return re.match(s).hasMatch();
}
} // namespace

WsprSpot wsprSpotAusNachricht(const QString& nachricht)
{
    WsprSpot s;
    s.message = nachricht.trimmed();
    const QStringList t = s.message.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (t.isEmpty()) { return s; }

    QString call = t.first();
    if (call.startsWith(QLatin1Char('<')) && call.endsWith(QLatin1Char('>'))) {
        call = call.mid(1, call.size() - 2);
    }
    s.call = call;
    if (t.size() >= 2 && istLocator(t.at(1))) {
        s.locator = t.at(1).toUpper();
    }
    if (t.size() >= 2) {
        bool ok = false;
        const int dbm = t.last().toInt(&ok);
        if (ok) { s.powerDbm = dbm; }
    }
    return s;
}

QUrl wsprNetMeldung(const WsprSpot& fund, double dialMhz,
                    const QString& eigenesRufzeichen,
                    const QString& eigenerLocator,
                    const QString& fassung, const QUrl& ziel)
{
    if (eigenesRufzeichen.isEmpty() || eigenerLocator.isEmpty()
        || fund.call.isEmpty() || fund.call.contains(QLatin1Char('.'))
        || !fund.slotStart.isValid() || dialMhz <= 0.0) {
        return {};
    }
    const QDateTime utc = fund.slotStart.toUTC();
    QUrlQuery q;
    // Werte einzeln kodieren: ein "+" oder "/" im Rufzeichen muss ankommen.
    const auto feld = [&q](const char* name, const QString& wert) {
        q.addQueryItem(QLatin1String(name),
                       QString::fromLatin1(QUrl::toPercentEncoding(wert)));
    };
    feld("function", QStringLiteral("wspr"));
    feld("rcall", eigenesRufzeichen);
    feld("rgrid", eigenerLocator);
    feld("rqrg", QString::number(dialMhz, 'f', 6));
    feld("date", utc.toString(QStringLiteral("yyMMdd")));
    feld("time", utc.toString(QStringLiteral("HHmm")));
    feld("sig", QString::number(qRound(fund.snrDb)));
    feld("dt", QString::number(double(fund.dtSec), 'f', 1));
    feld("drift", QString::number(fund.driftHz));
    feld("tqrg", QString::number(fund.freqMhz, 'f', 6));
    feld("tcall", fund.call);
    feld("tgrid", fund.locator);
    feld("dbm", fund.powerDbm >= 0 ? QString::number(fund.powerDbm) : QString());
    feld("version", fassung);
    feld("mode", QStringLiteral("2"));
    QUrl url = ziel;
    url.setQuery(q);
    return url;
}

// ── Der Faden ───────────────────────────────────────────────────────

class WsprDecoder::Arbeiter : public QObject {
    Q_OBJECT
public slots:
    void arbeite(QVector<float> slot, double dialMhz, QDateTime start,
                 QString dir, bool tief)
    {
        QVector<WsprSpot> funde;
        QString fehler;
#ifdef LONGPATH_HAS_WSPR
        zeus_wspr_spot_t roh[kMaxFunde];
        const QByteArray d = QDir::toNativeSeparators(dir).toUtf8();
        const QByteArray label = start.toUTC()
            .toString(QStringLiteral("yyMMdd_HHmm")).toLatin1();
        const int n = zeus_wspr_decode(slot.constData(), slot.size(),
                                       ZEUS_WSPR_SAMPLE_RATE, dialMhz,
                                       d.constData(), label.constData(),
                                       tief ? ZEUS_WSPR_FLAG_DEEP : 0,
                                       roh, kMaxFunde);
        if (n < 0) {
            fehler = QStringLiteral("wsprd error %1").arg(n);
        } else {
            for (int i = 0; i < n; ++i) {
                WsprSpot s = wsprSpotAusNachricht(
                    QString::fromLatin1(roh[i].message));
                s.slotStart = start;
                s.freqMhz   = roh[i].freq_mhz;
                s.snrDb     = roh[i].snr_db;
                s.dtSec     = roh[i].dt_sec;
                s.driftHz   = roh[i].drift_hz;
                funde.append(s);
            }
        }
#else
        Q_UNUSED(slot) Q_UNUSED(dialMhz) Q_UNUSED(dir) Q_UNUSED(tief)
        fehler = QStringLiteral("WSPR is not built into this version");
#endif
        emit fertig(start, funde, fehler);
    }
signals:
    void fertig(const QDateTime& start, const QVector<Longpath::WsprSpot>& funde,
                const QString& fehler);
};

WsprDecoder::WsprDecoder(QObject* parent)
    : QObject(parent)
{
    qRegisterMetaType<Longpath::WsprSpot>();
    qRegisterMetaType<QVector<Longpath::WsprSpot>>();

    m_dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
              + QStringLiteral("/wspr");

    m_faden = new QThread(this);
    m_faden->setObjectName(QStringLiteral("WsprDecoder"));
    m_faden->setStackSize(kStapelBytes);
    m_arbeiter = new Arbeiter;
    m_arbeiter->moveToThread(m_faden);
    connect(m_faden, &QThread::finished, m_arbeiter, &QObject::deleteLater);
    connect(m_arbeiter, &Arbeiter::fertig, this,
            [this](const QDateTime& start, const QVector<WsprSpot>& funde,
                   const QString& fehler) {
        m_beschaeftigt.store(false);
        if (!fehler.isEmpty()) {
            qCWarning(lcWspr).noquote() << "Slot" << start.toString(Qt::ISODate)
                                        << ":" << fehler;
            emit failed(start, fehler);
        } else {
            qCInfo(lcWspr).noquote() << "Slot" << start.toString(Qt::ISODate)
                                     << ":" << funde.size() << "Funde";
            emit decoded(start, funde);
        }
    }, Qt::QueuedConnection);
    m_faden->start();
}

WsprDecoder::~WsprDecoder()
{
    m_faden->quit();
    m_faden->wait();
}

bool WsprDecoder::available()
{
#ifdef LONGPATH_HAS_WSPR
    return true;
#else
    return false;
#endif
}

void WsprDecoder::setDataDir(const QString& pfad)
{
    m_dataDir = pfad;
}

bool WsprDecoder::decode(const QVector<float>& slot, double dialMhz,
                         const QDateTime& slotStartUtc)
{
    if (!available() || slot.isEmpty()) { return false; }
    bool erwartet = false;
    if (!m_beschaeftigt.compare_exchange_strong(erwartet, true)) {
        qCInfo(lcWspr) << "Vorheriger Slot rechnet noch -- dieser entfaellt";
        return false;
    }
    QDir().mkpath(m_dataDir);
    QMetaObject::invokeMethod(m_arbeiter, "arbeite", Qt::QueuedConnection,
                              Q_ARG(QVector<float>, slot),
                              Q_ARG(double, dialMhz),
                              Q_ARG(QDateTime, slotStartUtc),
                              Q_ARG(QString, m_dataDir),
                              Q_ARG(bool, m_deep));
    return true;
}

} // namespace Longpath

#include "WsprDecoder.moc"
