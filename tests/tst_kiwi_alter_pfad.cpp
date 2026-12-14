// SPDX-License-Identifier: GPL-3.0-or-later
//
// Alte Kiwi-Fassungen und der Pfad /ws/kiwi (2026-12-06).
//
// Live am Feuerkogel (relais-fk.flupo.org:8073, KiwiSDR v1.665): der
// Handschlag auf /ws/kiwi/<ts>/SND gelingt (101), der Kiwi schliesst aber
// sofort, ohne ein einziges MSG. Ueber /<ts>/SND antwortet er normal.
// Der Client versucht dann genau einmal den alten Pfad. Ein Kiwi, der
// vorher per MSG absagt (voll, Passwort), bekommt KEINEN zweiten Versuch.
//
// Ein Fake-Kiwi auf 127.0.0.1, der echte KiwiSdrClient, kein Fenster.
// Longpath-eigener Pruefstand, kein Port.
#include <QTcpServer>
#include <QTcpSocket>
#include <QWebSocket>
#include <QWebSocketServer>
#include <QtTest>

#include "core/KiwiSdrClient.h"

using namespace Longpath;

namespace {

class FakeKiwi : public QObject
{
public:
    // absageVorher: auf /ws/kiwi erst ein MSG schicken, dann schliessen.
    explicit FakeKiwi(bool kenntNeuenPfad, const QByteArray& absageVorher = {})
        : m_neu(kenntNeuenPfad), m_absage(absageVorher),
          m_ws(QStringLiteral("FakeKiwi"), QWebSocketServer::NonSecureMode)
    {
        connect(&m_tcp, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket* s = m_tcp.nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, this, [this, s]() { anfrage(s); });
            }
        });
        connect(&m_ws, &QWebSocketServer::newConnection, this, [this]() {
            while (QWebSocket* w = m_ws.nextPendingConnection()) {
                w->setParent(this);
                const QString pfad = w->requestUrl().path();
                m_pfade << pfad;
                const bool neuerPfad = pfad.startsWith(QStringLiteral("/ws/kiwi/"));
                if (neuerPfad && !m_neu) {
                    if (!m_absage.isEmpty()) { w->sendBinaryMessage(m_absage); }
                    w->close();
                    continue;
                }
                w->sendBinaryMessage(QByteArrayLiteral("MSG rx_chans=4"));
                w->sendBinaryMessage(QByteArrayLiteral("MSG version_maj=1 version_min=665"));
            }
        });
    }

    bool starte() { return m_tcp.listen(QHostAddress::LocalHost, 0); }
    quint16 port() const { return m_tcp.serverPort(); }
    QStringList pfade() const { return m_pfade; }
    int alte() const
    {
        int n = 0;
        for (const QString& p : m_pfade) { if (!p.startsWith(QStringLiteral("/ws/kiwi/"))) { ++n; } }
        return n;
    }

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
        const QByteArray body = "status=private\nusers=0\nusers_max=4\n";
        s->write("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: "
                 + QByteArray::number(body.size())
                 + "\r\nConnection: close\r\n\r\n" + body);
        s->disconnectFromHost();
    }

    bool m_neu;
    QByteArray m_absage;
    QTcpServer m_tcp;
    QWebSocketServer m_ws;
    QStringList m_pfade;
};

} // namespace

class TstKiwiAlterPfad : public QObject
{
    Q_OBJECT

private slots:
    void alterKiwiBekommtDenAltenPfad()
    {
        FakeKiwi kiwi(false);
        QVERIFY(kiwi.starte());
        KiwiSdrClient client;
        client.connectToEndpoint(QStringLiteral("127.0.0.1:%1").arg(kiwi.port()));
        QTRY_VERIFY_WITH_TIMEOUT(kiwi.alte() >= 1, 10000);
        QTest::qWait(500);
        QVERIFY2(client.state() != KiwiSdrClient::State::Error,
                 qPrintable(kiwi.pfade().join(QLatin1Char(' '))));
        // Erst der neue Pfad, dann der alte -- und kein dritter Anlauf.
        QVERIFY(kiwi.pfade().first().startsWith(QStringLiteral("/ws/kiwi/")));
        for (const QString& p : kiwi.pfade().mid(kiwi.pfade().size() - kiwi.alte())) {
            QVERIFY2(QRegularExpression(QStringLiteral("^/\\d+/(SND|W/F)$")).match(p).hasMatch(),
                     qPrintable(p));
        }
        client.disconnectFromEndpoint();
    }

    void neuerKiwiBleibtAufDemNeuenPfad()
    {
        FakeKiwi kiwi(true);
        QVERIFY(kiwi.starte());
        KiwiSdrClient client;
        client.connectToEndpoint(QStringLiteral("127.0.0.1:%1").arg(kiwi.port()));
        QTRY_VERIFY_WITH_TIMEOUT(kiwi.pfade().size() >= 2, 10000);
        QTest::qWait(500);
        QCOMPARE(kiwi.alte(), 0);
        client.disconnectFromEndpoint();
    }

    void absageMitMsgOhneZweitenVersuch()
    {
        FakeKiwi kiwi(false, QByteArrayLiteral("MSG too_busy=4"));
        QVERIFY(kiwi.starte());
        KiwiSdrClient client;
        client.connectToEndpoint(QStringLiteral("127.0.0.1:%1").arg(kiwi.port()));
        QTRY_VERIFY_WITH_TIMEOUT(kiwi.pfade().size() >= 1, 10000);
        QTest::qWait(1500);
        QCOMPARE(kiwi.alte(), 0);
        client.disconnectFromEndpoint();
    }
};

QTEST_MAIN(TstKiwiAlterPfad)
#include "tst_kiwi_alter_pfad.moc"
