// no-port-check: Longpath-original, no upstream equivalent.
//
// ── Spot ins DX-Cluster (2026-12-10) ────────────────────────────────
//
// Geprueft gegen ein nachgestelltes Cluster auf 127.0.0.1 -- ein echter
// Knoten bekommt aus einem Prueflauf nie einen Spot.
//
//   * was ueber die Leitung geht, Zeichen fuer Zeichen
//   * vor „Send spot" geht NICHTS hinaus
//   * ohne Rufzeichen oder ohne Cluster passiert nichts Falsches

#include <QtTest>

#include "core/DxClusterClient.h"
#include "core/DxSpotCommand.h"
#include "gui/widgets/RotorLogbookPanel.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"
#include "FensterFrist.h"

#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QTcpServer>
#include <QTcpSocket>

using namespace Longpath;

namespace {

// Ein Knoten, der nach dem Rufzeichen fragt und mitschreibt.
class FakeCluster : public QObject {
public:
    bool start()
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this]() {
            m_sock = m_server.nextPendingConnection();
            connect(m_sock, &QTcpSocket::readyRead, this,
                    [this]() { received += m_sock->readAll(); });
            m_sock->write("login: ");
        });
        return m_server.listen(QHostAddress::LocalHost, 0);
    }
    quint16 port() const { return m_server.serverPort(); }
    void say(const QByteArray& line)
    {
        if (m_sock) { m_sock->write(line + "\r\n"); }
    }
    QByteArray received;

private:
    QTcpServer  m_server;
    QTcpSocket* m_sock{nullptr};
};

QLineEdit* callField(QWidget& w)
{
    for (QLineEdit* e : w.findChildren<QLineEdit*>()) {
        if (e->placeholderText() == QStringLiteral("callsign")) { return e; }
    }
    return nullptr;
}

bool says(QWidget& w, const QString& part)
{
    for (QLabel* l : w.findChildren<QLabel*>()) {
        if (l->text().contains(part)) { return true; }
    }
    return false;
}

void grabTo(QWidget& w, const QString& name)
{
    const QString dir = qEnvironmentVariable("LONGPATH_GRAB_DIR");
    if (dir.isEmpty()) { return; }
    QTest::qWait(200);
    w.grab().save(dir + QLatin1Char('/') + name);
}

} // namespace

class TstDxSpot : public QObject {
    Q_OBJECT

private:
    // Funkgeraet mit einer Scheibe auf 14025.0 kHz in CW.
    static void tune(RadioModel& radio)
    {
        if (!radio.activeSlice()) { radio.addSlice(); }
        QVERIFY(radio.activeSlice());
        radio.activeSlice()->setDspMode(DSPMode::CWU);
        radio.activeSlice()->setFrequency(14025000.0);
    }

    static QPushButton* spotButton(RotorLogbookPanel& p)
    {
        return p.findChild<QPushButton*>(QStringLiteral("rotorLogSpot"));
    }

private slots:
    void commandLine_data()
    {
        QTest::addColumn<double>("mhz");
        QTest::addColumn<QString>("call");
        QTest::addColumn<QString>("comment");
        QTest::addColumn<QString>("line");

        QTest::newRow("kurzwelle") << 14.025 << "w1aw" << "CW" << "DX 14025.0 W1AW CW";
        QTest::newRow("zwei-meter") << 144.3 << " oe5sos/p " << "" << "DX 144300.0 OE5SOS/P";
        // Ein Zeilenumbruch waere ein zweiter Befehl an den Knoten.
        QTest::newRow("umbruch") << 14.025 << "W1AW" << "up 5\r\nbye" << "DX 14025.0 W1AW up 5 bye";
        QTest::newRow("umlaute") << 7.1 << "4U1UN" << QString::fromUtf8("Grüße — 73")
                                 << "DX 7100.0 4U1UN Gruesse 73";
        QTest::newRow("zu-lang") << 14.025 << "W1AW" << QString(40, QLatin1Char('x'))
                                 << QStringLiteral("DX 14025.0 W1AW ") + QString(30, QLatin1Char('x'));
        QTest::newRow("leer") << 14.025 << "" << "CW" << "";
        QTest::newRow("ohne-ziffer") << 14.025 << "HELLO" << "" << "";
        QTest::newRow("ohne-buchstabe") << 14.025 << "12345" << "" << "";
        QTest::newRow("fremde-zeichen") << 14.025 << "W1AW;bye" << "" << "";
        QTest::newRow("zwei-worte") << 14.025 << "W1 AW" << "" << "";
        QTest::newRow("keine-frequenz") << 0.0 << "W1AW" << "" << "";
    }

    void commandLine()
    {
        QFETCH(double, mhz);
        QFETCH(QString, call);
        QFETCH(QString, comment);
        QFETCH(QString, line);
        QCOMPARE(DxSpotCommand::build(mhz, call, comment), line);
    }

    void withoutCallsignThereIsNoSheet()
    {
        RadioModel radio;
        tune(radio);
        RotorLogbookPanel p(&radio, nullptr, nullptr);
        p.resize(317, 733);
        p.show();
        QVERIFY(QTest::qWaitForWindowExposed(&p, kFensterFrist));
        QPushButton* spot = spotButton(p);
        QVERIFY(spot && spot->isVisible());

        QTest::mouseClick(spot, Qt::LeftButton);
        QVERIFY(!p.findChild<QDialog*>(QStringLiteral("spotDialog")));
        QVERIFY(says(p, QStringLiteral("type the callsign first")));
    }

    void withoutClusterNothingCanBeSent()
    {
        RadioModel radio;
        tune(radio);
        RotorLogbookPanel p(&radio, nullptr, nullptr);
        p.resize(317, 733);
        p.show();
        QVERIFY(QTest::qWaitForWindowExposed(&p, kFensterFrist));
        callField(p)->setText(QStringLiteral("W1AW"));

        QTest::mouseClick(spotButton(p), Qt::LeftButton);
        auto* dlg = p.findChild<QDialog*>(QStringLiteral("spotDialog"));
        QVERIFY(dlg);
        auto* send = dlg->findChild<QPushButton*>(QStringLiteral("spotSend"));
        QVERIFY(send && !send->isEnabled());
        QVERIFY(says(*dlg, QStringLiteral("DX cluster not connected")));
        grabTo(*dlg, QStringLiteral("spot-blatt-ohne-cluster.png"));
        dlg->reject();
    }

    void sendsExactlyWhatTheSheetShowed()
    {
        FakeCluster node;
        QVERIFY(node.start());
        RadioModel radio;
        tune(radio);
        radio.dxCluster()->connectToCluster(QStringLiteral("127.0.0.1"), node.port(),
                                            QStringLiteral("OE5SOS"));
        QTRY_COMPARE(node.received, QByteArray("OE5SOS\r\n"));
        node.received.clear();

        RotorLogbookPanel p(&radio, nullptr, nullptr);
        p.resize(317, 733);
        p.show();
        QVERIFY(QTest::qWaitForWindowExposed(&p, kFensterFrist));
        callField(p)->setText(QStringLiteral("w1aw"));
        grabTo(p, QStringLiteral("spot-feld.png"));

        QTest::mouseClick(spotButton(p), Qt::LeftButton);
        auto* dlg = p.findChild<QDialog*>(QStringLiteral("spotDialog"));
        QVERIFY(dlg);
        auto* readout = dlg->findChild<QLabel*>(QStringLiteral("spotReadout"));
        auto* comment = dlg->findChild<QLineEdit*>(QStringLiteral("spotComment"));
        auto* send = dlg->findChild<QPushButton*>(QStringLiteral("spotSend"));
        QVERIFY(readout && comment && send);
        QCOMPARE(readout->text(), QStringLiteral("14025.0 kHz   W1AW"));
        QCOMPARE(comment->text(), QStringLiteral("CW"));
        QVERIFY(send->isEnabled() && send->isDefault());
        grabTo(*dlg, QStringLiteral("spot-blatt.png"));

        // Bis hierher ist nichts hinausgegangen.
        QTest::qWait(200);
        QCOMPARE(node.received, QByteArray());

        // Weitergedreht, waehrend das Blatt offen ist: es gilt, was dasteht.
        radio.activeSlice()->setFrequency(14100000.0);
        comment->setText(QStringLiteral("up 5"));
        const QPointer<QDialog> sheet(dlg);
        QTest::keyClick(comment, Qt::Key_Return);
        QTRY_COMPARE(node.received, QByteArray("DX 14025.0 W1AW up 5\r\n"));
        QTRY_VERIFY(!sheet);
        QVERIFY(says(p, QStringLiteral("Spot sent")));

        node.say("DX de OE5SOS:     14025.0  W1AW         up 5                           1234Z");
        QTRY_VERIFY(says(p, QStringLiteral("Spot is on the cluster: W1AW")));
        grabTo(p, QStringLiteral("spot-bestaetigt.png"));

        // Genau eine Zeile, kein zweites Mal.
        QCOMPARE(node.received, QByteArray("DX 14025.0 W1AW up 5\r\n"));
        radio.dxCluster()->disconnect();
    }

    void cancelSendsNothing()
    {
        FakeCluster node;
        QVERIFY(node.start());
        RadioModel radio;
        tune(radio);
        radio.dxCluster()->connectToCluster(QStringLiteral("127.0.0.1"), node.port(),
                                            QStringLiteral("OE5SOS"));
        QTRY_COMPARE(node.received, QByteArray("OE5SOS\r\n"));
        node.received.clear();

        RotorLogbookPanel p(&radio, nullptr, nullptr);
        p.resize(317, 733);
        p.show();
        QVERIFY(QTest::qWaitForWindowExposed(&p, kFensterFrist));
        callField(p)->setText(QStringLiteral("W1AW"));
        QTest::mouseClick(spotButton(p), Qt::LeftButton);
        auto* dlg = p.findChild<QDialog*>(QStringLiteral("spotDialog"));
        QVERIFY(dlg);
        const QPointer<QDialog> sheet(dlg);
        QTest::keyClick(dlg, Qt::Key_Escape);
        QTRY_VERIFY(!sheet);
        QTest::qWait(200);
        QCOMPARE(node.received, QByteArray());
        radio.dxCluster()->disconnect();
    }
};

QTEST_MAIN(TstDxSpot)
#include "tst_dx_spot.moc"
