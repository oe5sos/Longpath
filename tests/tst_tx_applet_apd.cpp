// SPDX-License-Identifier: GPL-3.0-or-later
// no-port-check: Longpath-eigener Prueflauf, kein Port.
// =================================================================
// tests/tst_tx_applet_apd.cpp  (Longpath)
// =================================================================
//
// Betreiber 2026-11-28: die Vorverzerrung der Flex (APD) „sollte
// unbedingt gebaut werden" — als Knopf im Sendefeld, nicht nur tief
// im Setup. Die Statuszeilen sind die an der FLEX-8400 gemessenen.
// =================================================================

#include <QtTest/QtTest>
#include <QApplication>
#include <QPushButton>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>

#include "core/AppSettings.h"
#include "core/BoardCapabilities.h"
#include "core/FlexRadioDiscovery.h"
#include "gui/applets/TxApplet.h"
#include "models/RadioModel.h"

using namespace Longpath;

namespace {
void meldeApd(RadioModel& m, bool an)
{
    m.flexApdStatusForTest(
        QStringLiteral("apd"),
        {{QStringLiteral("enable"), an ? QStringLiteral("1") : QStringLiteral("0")},
         {QStringLiteral("configurable"), QStringLiteral("1")}});
}
/// Eine falsche Maschine auf 127.0.0.1 (nach tst_flex_zoomzug): sie
/// merkt sich die Befehle und beantwortet `apd enable=N` so, wie die
/// 8400 es tat — Code 0, danach die Zustandszeile.
class FalscheMaschine : public QObject
{
public:
    QStringList befehle;
    bool lehntAb{false};

    bool hoeren()
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            m_client = m_server.nextPendingConnection();
            connect(m_client, &QTcpSocket::readyRead, this, [this] { lesen(); });
            schreiben(QStringLiteral("V1.4.0.0"));
            schreiben(QStringLiteral("H5081495E"));
        });
        return m_server.listen(QHostAddress::LocalHost, 0);
    }
    quint16 port() const { return m_server.serverPort(); }

    void schreiben(const QString& zeile)
    {
        if (m_client) {
            m_client->write((zeile + QLatin1Char('\n')).toUtf8());
            m_client->flush();
        }
    }

private:
    void lesen()
    {
        m_puffer.append(m_client->readAll());
        int nl;
        while ((nl = m_puffer.indexOf('\n')) >= 0) {
            const QString zeile = QString::fromUtf8(m_puffer.left(nl)).trimmed();
            m_puffer.remove(0, nl + 1);
            const int pipe = zeile.indexOf(QLatin1Char('|'));
            if (!zeile.startsWith(QLatin1Char('C')) || pipe < 0) { continue; }
            const QString seq = zeile.mid(1, pipe - 1);
            const QString befehl = zeile.mid(pipe + 1);
            befehle << befehl;
            const bool apd = befehl.startsWith(QLatin1String("apd enable="));
            const QString code = (apd && lehntAb) ? QStringLiteral("50001000|")
                                                  : QStringLiteral("0|");
            schreiben(QStringLiteral("R%1|%2").arg(seq, code));
            if (befehl == QLatin1String("sub apd all")) {
                schreiben(QStringLiteral("S5081495E|apd enable=0 configurable=1"));
            } else if (apd && !lehntAb) {
                schreiben(QStringLiteral("S5081495E|apd enable=%1 configurable=1")
                              .arg(befehl.right(1)));
            }
        }
    }

    QTcpServer  m_server;
    QTcpSocket* m_client{nullptr};
    QByteArray  m_puffer;
};

RadioInfo flexInfo(quint16 port)
{
    RadioInfo info;
    info.protocol   = ProtocolVersion::Flex;
    info.boardType  = HPSDRHW::Flex8400;
    info.name       = QStringLiteral("FLEX-8400 (Pruefstand)");
    info.macAddress = QStringLiteral("00:1C:2D:05:34:28");
    info.address    = QHostAddress(QHostAddress::LocalHost);
    info.port       = port;
    return info;
}

}  // namespace

class TestTxAppletApd : public QObject
{
    Q_OBJECT

private slots:
    void init() { AppSettings::instance().clear(); }

    // Ohne Meldung der Maschine kein Knopf.
    void ohneMeldungUnsichtbar()
    {
        RadioModel model;
        TxApplet applet(&model);
        QVERIFY(applet.apdButton());
        QVERIFY(applet.apdButton()->isHidden());
    }

    // Die Stellung folgt der Maschine, in beide Richtungen.
    void folgtDerMaschine()
    {
        RadioModel model;
        TxApplet applet(&model);
        meldeApd(model, false);
        QVERIFY(!applet.apdButton()->isHidden());
        QVERIFY(!applet.apdButton()->isChecked());
        meldeApd(model, true);
        QVERIFY(applet.apdButton()->isChecked());
        meldeApd(model, false);
        QVERIFY(!applet.apdButton()->isChecked());
    }

    // Auch wenn die Meldung VOR dem Bau des Feldes kam.
    void meldungVorDemBau()
    {
        RadioModel model;
        meldeApd(model, true);
        TxApplet applet(&model);
        QVERIFY(!applet.apdButton()->isHidden());
        QVERIFY(applet.apdButton()->isChecked());
    }

    // Ein Klick, der nicht ankommt (keine Verbindung), behauptet nichts.
    void klickOhneVerbindungBleibtAus()
    {
        RadioModel model;
        TxApplet applet(&model);
        meldeApd(model, false);
        applet.apdButton()->click();
        QVERIFY(!applet.apdButton()->isChecked());
    }

    // APD nimmt den Platz von PS-A ein, auch wenn die Faehigkeiten
    // erst danach eintreffen.
    void stattPsA()
    {
        RadioModel model;
        TxApplet applet(&model);
        auto* psa = applet.findChild<QPushButton*>(QStringLiteral("TxAppletPsaBtn"));
        QVERIFY(psa);
        meldeApd(model, false);
        QVERIFY(psa->isHidden());
        BoardCapabilities caps = BoardCapsTable::forBoard(HPSDRHW::OrionMKII);
        applet.setBoardCapabilities(caps);
        QVERIFY(psa->isHidden());
    }

    // Der ganze Weg ueber einen echten Socket: bestellen, anzeigen,
    // klicken, Befehl am Draht, Rueckmeldung, Stellung.
    void klickSchaltetDieMaschine()
    {
        FalscheMaschine radio;
        QVERIFY(radio.hoeren());
        RadioModel model;
        TxApplet applet(&model);
        model.connectToRadio(flexInfo(radio.port()));

        QTRY_VERIFY(radio.befehle.contains(QStringLiteral("sub apd all")));
        QTRY_VERIFY(!applet.apdButton()->isHidden());
        QVERIFY(!applet.apdButton()->isChecked());

        applet.apdButton()->click();
        QTRY_VERIFY(radio.befehle.contains(QStringLiteral("apd enable=1")));
        QTRY_VERIFY(applet.apdButton()->isChecked());

        applet.apdButton()->click();
        QTRY_VERIFY(radio.befehle.contains(QStringLiteral("apd enable=0")));
        QTRY_VERIFY(!applet.apdButton()->isChecked());
    }

    // Lehnt die Maschine ab, bleibt der Knopf aus.
    void abgelehntBleibtAus()
    {
        FalscheMaschine radio;
        radio.lehntAb = true;
        QVERIFY(radio.hoeren());
        RadioModel model;
        TxApplet applet(&model);
        model.connectToRadio(flexInfo(radio.port()));
        QTRY_VERIFY(!applet.apdButton()->isHidden());

        applet.apdButton()->click();
        QTRY_VERIFY(radio.befehle.contains(QStringLiteral("apd enable=1")));
        QTest::qWait(200);
        QVERIFY(!applet.apdButton()->isChecked());
    }

    // Mit APD stehen sieben Schalter in der Reihe; „2-Tone“ muss in
    // der schmalen Spalte (305 px, wie beim Betreiber) ganz bleiben.
    void zweiTonBleibtLesbar()
    {
        RadioModel model;
        TxApplet applet(&model);
        meldeApd(model, false);
        applet.resize(305, applet.sizeHint().height());
        applet.show();
        QApplication::processEvents();
        QPushButton* b = applet.twoToneButton();
        const int text = b->fontMetrics().horizontalAdvance(b->text());
        qInfo() << "2-Tone: Knopf" << b->width() << "Text" << text;
        QVERIFY(b->width() >= text + 6);
    }

    void rechtsklickOeffnetSetup()
    {
        RadioModel model;
        TxApplet applet(&model);
        meldeApd(model, false);
        QSignalSpy spy(&applet, &TxApplet::openFlexApdSetupRequested);
        emit applet.apdButton()->customContextMenuRequested(QPoint(1, 1));
        QCOMPARE(spy.count(), 1);
    }
};

QTEST_MAIN(TestTxAppletApd)
#include "tst_tx_applet_apd.moc"
