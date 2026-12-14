// no-port-check: Longpath test of a NereusSDR-original class.
// =================================================================
// tests/tst_pst_rotator_listener.cpp  (Longpath)
// =================================================================
// Andere Programme drehen den Rotor (2026-12-13): PstRotator-Befehle lesen,
// ueber 127.0.0.1 empfangen und an den RotorController geben; ein belegter
// Port zeigt sich als belegt; aus heisst: kein Hoeren.
//
// Modification history (Longpath):
//   2026-12-13 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QSignalSpy>
#include <QStandardPaths>
#include <QUdpSocket>
#include <QtTest>

#include "core/AppSettings.h"
#include "core/PstRotatorListener.h"
#include "core/RotorController.h"

using namespace Longpath;

namespace {

class FakeRotor : public RotorController {
public:
    using RotorController::RotorController;
    QString description() const override { return QStringLiteral("fake"); }
    State state() const override { return m_state; }
    double azimuth() const override { return 0.0; }
    bool hasFreshPosition() const override { return false; }
    void connectToRotor() override { m_state = State::Idle; }
    void disconnectFromRotor() override { m_state = State::Disconnected; }
    void moveTo(double az) override { ziele.append(az); }
    void stop() override { ++stopps; }
    State m_state{State::Idle};
    QList<double> ziele;
    int stopps{0};
};

quint16 freierPort()
{
    QUdpSocket s;
    s.bind(QHostAddress::LocalHost, 0);
    return s.localPort();
}

} // namespace

class TstPstRotatorListener : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void parseDieDreiBefehle()
    {
        PstRotatorListener::Command c;
        QVERIFY(PstRotatorListener::parse("<PST><AZIMUTH>273</AZIMUTH></PST>", &c));
        QCOMPARE(c.azimuthDeg, 273.0);
        QVERIFY(PstRotatorListener::parse("<PST><AZIMUTH>-90</AZIMUTH></PST>", &c));
        QCOMPARE(c.azimuthDeg, 270.0);
        QVERIFY(PstRotatorListener::parse("<PST><AZIMUTH>370</AZIMUTH></PST>\0", &c));
        QCOMPARE(c.azimuthDeg, 10.0);
        QVERIFY(PstRotatorListener::parse("<PST><STOP>1</STOP></PST>", &c));
        QVERIFY(c.stop);
        QVERIFY(PstRotatorListener::parse("<PST><ELEVATION>30</ELEVATION></PST>", &c));
        QCOMPARE(c.elevationDeg, 30.0);
        QCOMPARE(c.azimuthDeg, -1.0);
        QVERIFY(PstRotatorListener::parse("<PST><AZIMUTH>12</AZIMUTH><ELEVATION>5</ELEVATION></PST>", &c));
        QCOMPARE(c.azimuthDeg, 12.0);
    }

    void parseLehntAb()
    {
        QVERIFY(!PstRotatorListener::parse("", nullptr));
        QVERIFY(!PstRotatorListener::parse("<PST></PST>", nullptr));
        QVERIFY(!PstRotatorListener::parse("<PST><AZIMUTH>x</AZIMUTH></PST>", nullptr));
        QVERIFY(!PstRotatorListener::parse("<PST><STOP>0</STOP></PST>", nullptr));
        QVERIFY(!PstRotatorListener::parse("<PST><ELEVATION>-1</ELEVATION></PST>", nullptr));
        QVERIFY(!PstRotatorListener::parse("<PST><AZIMUTH>1</AZIMUTH>x</PST>", nullptr));
        QVERIFY(!PstRotatorListener::parse("AZIMUTH 90", nullptr));
    }

    void dreht()
    {
        FakeRotor rotor;
        PstRotatorListener l([&rotor]() { return &rotor; });
        l.handleDatagram("<PST><AZIMUTH>45</AZIMUTH></PST>");
        QCOMPARE(rotor.ziele, QList<double>{45.0});
        l.handleDatagram("<PST><STOP>1</STOP></PST>");
        QCOMPARE(rotor.stopps, 1);
        // Hoehe allein: Longpath dreht nur im Azimut.
        l.handleDatagram("<PST><ELEVATION>30</ELEVATION></PST>");
        QCOMPARE(rotor.ziele.size(), 1);
    }

    void ohneRotorAbgelehnt()
    {
        FakeRotor rotor;
        rotor.m_state = RotorController::State::Disconnected;
        PstRotatorListener l([&rotor]() { return &rotor; });
        l.handleDatagram("<PST><AZIMUTH>45</AZIMUTH></PST>");
        QVERIFY(rotor.ziele.isEmpty());
        QVERIFY(l.lastCommandRefused());
        PstRotatorListener ohne([]() { return static_cast<RotorController*>(nullptr); });
        ohne.handleDatagram("<PST><STOP>1</STOP></PST>");
        QVERIFY(ohne.lastCommandRefused());
    }

    // Der ganze Weg ueber 127.0.0.1, und aus heisst: niemand hoert.
    void ueberDasNetz()
    {
        const quint16 port = freierPort();
        AppSettings::instance().setValue(QLatin1String(PstRotatorListener::kPortKey), int(port));
        FakeRotor rotor;
        PstRotatorListener l([&rotor]() { return &rotor; });
        l.loadSettings();
        QCOMPARE(l.state(), PstRotatorListener::State::Off);
        l.setEnabled(true);
        QCOMPARE(l.state(), PstRotatorListener::State::Listening);
        QUdpSocket sender;
        sender.writeDatagram(QByteArray("<PST><AZIMUTH>273</AZIMUTH></PST>"),
                             QHostAddress::LocalHost, port);
        QTRY_COMPARE(rotor.ziele, QList<double>{273.0});
        QVERIFY(l.statusText().contains(QStringLiteral("273")));
        l.setEnabled(false);
        QCOMPARE(l.state(), PstRotatorListener::State::Off);
        sender.writeDatagram(QByteArray("<PST><AZIMUTH>10</AZIMUTH></PST>"),
                             QHostAddress::LocalHost, port);
        QTest::qWait(200);
        QCOMPARE(rotor.ziele.size(), 1);
    }

    // Ein Port, den schon ein anderes Programm haelt, wird nicht geteilt.
    void belegterPort()
    {
        QUdpSocket anderer;
        // Der andere wuerde teilen (wie manche Programme): Longpath darf
        // trotzdem nicht mitlesen, sonst hoert jeder nur einen Teil.
        const quint16 p = freierPort();
        QVERIFY(anderer.bind(QHostAddress::LocalHost, p,
                             QAbstractSocket::ShareAddress | QAbstractSocket::ReuseAddressHint));
        AppSettings::instance().setValue(QLatin1String(PstRotatorListener::kPortKey),
                                         int(anderer.localPort()));
        FakeRotor rotor;
        PstRotatorListener l([&rotor]() { return &rotor; });
        l.setRetryIntervalForTesting(50);
        l.loadSettings();
        l.setEnabled(true);
        QCOMPARE(l.state(), PstRotatorListener::State::PortInUse);
        QVERIFY(l.statusText().contains(QString::number(anderer.localPort())));
        // Wird er frei, hoert Longpath von selbst.
        anderer.close();
        QTRY_COMPARE(l.state(), PstRotatorListener::State::Listening);
        l.setEnabled(false);
    }
};

QTEST_MAIN(TstPstRotatorListener)
#include "tst_pst_rotator_listener.moc"
