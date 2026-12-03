// SPDX-License-Identifier: GPL-3.0-or-later
//
// Lehnt ein Kiwi ab, steht der GRUND im Kiwi-Wasserfall-Panel (2026-12-01).
//
// Live an Martins Station, 01.12. 12:43:37: witikiwi meldete
//
//   MSG ip_limit=120,<IP>
//
// ("allows only 120 minutes per 24 hours from each IP address"), das Panel
// zeigte aber nur "Disconnected – connection error". Dieser Pruefstand faehrt
// den ganzen Weg: ein Fake-Kiwi auf 127.0.0.1 beantwortet /status und nimmt
// die WebSockets an, schickt genau diese Absage -- der echte KiwiSdrClient
// (im Faden des Managers) liest sie, und der Streifen im Panel muss das
// Tageslimit nennen, umgebrochen statt abgeschnitten, auch bei 200 px.
//
// Longpath-eigener Pruefstand, kein Port.
#include <QFontMetrics>
#include <QLabel>
#include <QScopeGuard>
#include <QTcpServer>
#include <QTcpSocket>
#include <QWebSocket>
#include <QWebSocketServer>
#include <QtTest>

#include "core/KiwiSdrManager.h"
#include "gui/KiwiWaterfallPanel.h"
#include "gui/KiwiWaterfallStripWidget.h"
#include "gui/MainWindow.h"
#include "gui/widgets/KiwiLostOverlay.h"

using namespace Longpath;

namespace {

// Ein Kiwi, der jeden ablehnt: /status antwortet normal, jeder WebSocket
// bekommt sofort die Absage als MSG-Rahmen (so sendet KiwiSDR sie).
class FakeKiwi : public QObject
{
public:
    explicit FakeKiwi(const QByteArray& absage)
        : m_absage(absage),
          m_ws(QStringLiteral("FakeKiwi"), QWebSocketServer::NonSecureMode)
    {
        connect(&m_tcp, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket* s = m_tcp.nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, this, [this, s]() { anfrage(s); });
            }
        });
        connect(&m_ws, &QWebSocketServer::newConnection, this, [this]() {
            while (QWebSocket* w = m_ws.nextPendingConnection()) {
                ++m_websockets;
                w->setParent(this);
                w->sendBinaryMessage(m_absage);
            }
        });
    }

    bool starte() { return m_tcp.listen(QHostAddress::LocalHost, 0); }
    quint16 port() const { return m_tcp.serverPort(); }
    int websockets() const { return m_websockets; }

private:
    void anfrage(QTcpSocket* s)
    {
        const QByteArray kopf = s->peek(8192);
        if (!kopf.contains("\r\n\r\n")) { return; }
        disconnect(s, &QTcpSocket::readyRead, this, nullptr);
        if (kopf.toLower().contains("upgrade: websocket")) {
            m_ws.handleConnection(s);
            return;
        }
        s->readAll();
        const QByteArray body = "status=active\nusers=0\nusers_max=4\n";
        s->write("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: "
                 + QByteArray::number(body.size())
                 + "\r\nConnection: close\r\n\r\n" + body);
        s->disconnectFromHost();
    }

    QByteArray m_absage;
    QTcpServer m_tcp;
    QWebSocketServer m_ws;
    int m_websockets{0};
};

void clearProfiles(KiwiSdrManager* mgr)
{
    for (const KiwiSdrAntennaProfile& p : mgr->profiles()) { mgr->removeProfile(p.id); }
}

} // namespace

class TstKiwiAbsageGrund : public QObject
{
    Q_OBJECT

private slots:
    void dasTageslimitStehtImPanel()
    {
        FakeKiwi kiwi("MSG ip_limit=120,203.0.113.7");
        QVERIFY(kiwi.starte());

        auto* mw = new MainWindow();
        mw->show();
        QVERIFY(QTest::qWaitForWindowExposed(mw, 15000));
        auto closeGuard = qScopeGuard([&]{ mw->close(); });

        KiwiSdrManager* mgr = mw->kiwiSdrManagerForTest();
        QVERIFY(mgr);
        clearProfiles(mgr);
        const QString a = mgr->addProfile(
            QStringLiteral("Witi"), QStringLiteral("127.0.0.1:%1").arg(kiwi.port()));
        mw->setKiwiOwnSignalProfileForTest(a);
        mw->setKiwiOwnSignalForTest(true);

        QTRY_VERIFY_WITH_TIMEOUT(mgr->state(a) == KiwiSdrClient::State::Error, 20000);
        QVERIFY2(kiwi.websockets() > 0, "die Absage kam nicht ueber den WebSocket");
        QCOMPARE(mgr->stateReason(a), QStringLiteral("ip_limit=120"));

        KiwiWaterfallStripWidget* strip = mw->kiwiWaterfallPanelForTest()->stripForTest(a);
        QVERIFY(strip);
        KiwiLostOverlay* overlay = strip->lostOverlayForTest();
        QTRY_VERIFY(!overlay->isHidden());
        auto* titel = overlay->findChild<QLabel*>(QStringLiteral("kiwiLostTitle"));
        QVERIFY(titel);
        const QString text = titel->text();
        QVERIFY2(!text.contains(QStringLiteral("connection error")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("Daily limit")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("120 min per 24 h")), qPrintable(text));
        // Der ganze Servertext beim Ueberfahren.
        QVERIFY2(overlay->toolTip().contains(QStringLiteral("120 minutes per 24 hours")),
                 qPrintable(overlay->toolTip()));

        // Schmales Panel: der Titel bricht um, nichts wird abgeschnitten.
        overlay->resize(200, 180);
        QCoreApplication::processEvents();
        QVERIFY(titel->wordWrap());
        QCOMPARE(titel->text(), text);
        const QRect noetig = titel->fontMetrics().boundingRect(
            QRect(0, 0, titel->width(), 10000), Qt::TextWordWrap | Qt::AlignCenter, text);
        QVERIFY2(titel->width() <= overlay->width(),
                 qPrintable(QStringLiteral("%1 > %2").arg(titel->width()).arg(overlay->width())));
        QVERIFY2(noetig.width() <= titel->width() && noetig.height() <= titel->height(),
                 qPrintable(QStringLiteral("braucht %1x%2, hat %3x%4")
                                .arg(noetig.width()).arg(noetig.height())
                                .arg(titel->width()).arg(titel->height())));

        mw->setKiwiOwnSignalForTest(false);
        clearProfiles(mgr);
    }

    void jederBekannteGrundHatEinenKurzenTitel()
    {
        struct Fall { const char* reason; const char* erwartet; };
        const Fall faelle[] = {
            {"ip_limit=120", "Daily limit reached on this Kiwi (120 min per 24 h)"},
            {"ip_limit", "Daily limit reached on this Kiwi"},
            {"badp=1", "password"},
            {"password_timeout", "password"},
            {"badp=3", "blocks your IP"},
            {"badp=5", "public access"},
            {"badp=6", "maintenance"},
            {"down=1", "maintenance"},
            {"down=0", "switched off"},
            {"ext_api=0", "programs like Longpath"},
            {"inactivity_timeout=30", "Session time limit reached (30 min)"},
            {"exclusive_use", "exclusive use"},
            {"kiwi_kick", "operator"},
        };
        for (const Fall& f : faelle) {
            const QString t = KiwiLostOverlay::reasonTitle(QString::fromLatin1(f.reason),
                                                           QStringLiteral("ganz langer Text"));
            QVERIFY2(t.contains(QString::fromLatin1(f.erwartet)),
                     qPrintable(QStringLiteral("%1 -> %2").arg(QString::fromLatin1(f.reason), t)));
        }

        // Rueckfall: der Servertext, erster Satz, gekuerzt -- nicht "Fehler".
        QCOMPARE(KiwiLostOverlay::reasonTitle(
                     QString(), QStringLiteral("KiwiSDR sound connection closed during "
                                               "setup. Identity: OE5SOS.")),
                 QStringLiteral("KiwiSDR sound connection closed during setup."));
        const QString lang = KiwiLostOverlay::reasonTitle(
            QString(), QString(QStringLiteral("wort ")).repeated(40));
        QVERIFY2(lang.size() <= 90 && lang.endsWith(QStringLiteral("…")), qPrintable(lang));
        QVERIFY(KiwiLostOverlay::reasonTitle(QString(), QString()).isEmpty());
    }
};

QTEST_MAIN(TstKiwiAbsageGrund)
#include "tst_kiwi_absage_grund.moc"
