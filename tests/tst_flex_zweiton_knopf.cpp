// SPDX-License-Identifier: GPL-3.0-or-later
// no-port-check: Longpath-eigener Prueflauf, kein Port.
// =================================================================
// tests/tst_flex_zweiton_knopf.cpp  (Longpath)
// =================================================================
//
// Betreiber 2026-11-29: der Knopf „2-Tone“ soll auch an der Flex
// wirken. Bis dahin ging er an Longpaths eigenen Generator, den es an
// der Flex nicht gibt: er blieb gedrueckt, und nichts geschah.
//
// Gefahren wird die BEDIENUNG: echtes Hauptfenster (nur dort ist der
// TUNE-Weg zur Flex verdrahtet), echte Knoepfe, und am anderen Ende
// eine falsche Maschine auf 127.0.0.1, die die Befehle mitschreibt und
// ihren Sendezustand meldet. Es sendet nichts.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-29 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest/QtTest>

#include <QCheckBox>
#include <QPushButton>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>

#include <cmath>

#include "core/AppSettings.h"
#include "core/FlexRadioConnection.h"
#include "core/FlexRadioDiscovery.h"
#include "core/FlexVitaReader.h"
#include "core/FlexVitaStream.h"
#include "flex_vita_golden.h"
#include "core/MoxController.h"
#include "core/SwrSweepController.h"
#include "core/TxInterlockPolicy.h"
#include "gui/MainWindow.h"
#include "gui/applets/TxApplet.h"
#include "gui/chrome/TxSwitchBar.h"
#include "gui/setup/TestTwoTonePage.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"
#include "models/TransmitModel.h"

using namespace Longpath;

namespace {

/// Eine falsche Maschine: sie quittiert jeden Befehl mit Code 0 und
/// meldet `transmit tune=` / `tune_mode=` zurueck, wie die 8400 es tut.
class FalscheMaschine : public QObject
{
public:
    QStringList befehle;
    bool sperrt{false};   // Verriegelung der Maschine: nicht senden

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

    void zustand(const QString& rumpf)
    {
        schreiben(QStringLiteral("S5081495E|") + rumpf);
    }
    /// Die Maschine beendet den Traeger von sich aus (Frontplatte,
    /// Verriegelung, Zeitgrenze).
    void beendetTraegerSelbst()
    {
        m_tune = false;
        meldeSendezustand();
    }
    /// Der Traeger wurde an der Maschine selbst begonnen.
    void beginntTraegerSelbst()
    {
        m_tune = true;
        meldeSendezustand();
    }

    /// Die Leitung reisst: ohne Abschied, mitten in allem.
    void reisstAb()
    {
        if (m_client) {
            m_client->abort();
            m_client = nullptr;
        }
        m_puffer.clear();
    }

    /// Stelle des ersten Befehls `b` ab `ab`, sonst -1.
    int stelle(const QString& b, int ab = 0) const
    {
        return int(befehle.indexOf(b, ab));
    }

private:
    void schreiben(const QString& zeile)
    {
        if (m_client) {
            m_client->write((zeile + QLatin1Char('\n')).toUtf8());
            m_client->flush();
        }
    }
    void meldeSendezustand()
    {
        zustand(QStringLiteral("transmit tune=%1 tune_mode=%2")
                    .arg(m_tune ? 1 : 0)
                    .arg(m_zweiton ? QStringLiteral("two_tone")
                                   : QStringLiteral("single_tone")));
    }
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

            QString antwort;
            if (befehl.startsWith(QLatin1String("client gui"))) {
                antwort = QStringLiteral("11112222-3333-4444-5555-666677778888");
            } else if (befehl == QLatin1String("slice list")) {
                antwort = QStringLiteral("0");
            }
            schreiben(QStringLiteral("R%1|0|%2").arg(seq, antwort));

            if (befehl == QLatin1String("slice list")) {
                zustand(QStringLiteral("slice 0 in_use=1 RF_frequency=14.200000 "
                                       "mode=USB tx=1 audio_level=50 audio_mute=0 "
                                       "client_handle=0x5081495E"));
                zustand(sperrt
                    ? QStringLiteral("interlock state=NOT_READY "
                                     "reason=OUT_OF_PA_RANGE tx_allowed=0")
                    : QStringLiteral("interlock state=READY reason= tx_allowed=1"));
                meldeSendezustand();
            } else if (befehl == QLatin1String("transmit tune 1")) {
                beginntTraegerSelbst();
            } else if (befehl == QLatin1String("transmit tune 0")) {
                beendetTraegerSelbst();
            } else if (befehl.startsWith(QLatin1String("transmit set tune_mode="))) {
                m_zweiton = befehl.endsWith(QLatin1String("two_tone"));
                meldeSendezustand();
            }
        }
    }

    QTcpServer  m_server;
    QTcpSocket* m_client{nullptr};
    QByteArray  m_puffer;
    bool        m_tune{false};
    bool        m_zweiton{false};
};

/// Ein Messwertpaket (Klasse 0x8002), Kopf wie in tst_flex_vita_reader.
QByteArray messwerte(const QVector<QPair<quint16, qint16>>& paare)
{
    QByteArray p = QByteArray::fromHex(
        LongpathTest::FlexVitaGolden::kFftKopfA).left(FlexVita::kHeaderBytes);
    p[14] = static_cast<char>(0x80);
    p[15] = static_cast<char>(0x02);
    for (const auto& pa : paare) {
        const quint16 roh = static_cast<quint16>(pa.second);
        p.append(static_cast<char>((pa.first >> 8) & 0xFF));
        p.append(static_cast<char>(pa.first & 0xFF));
        p.append(static_cast<char>((roh >> 8) & 0xFF));
        p.append(static_cast<char>(roh & 0xFF));
    }
    return p;
}

const QString kZwei  = QStringLiteral("transmit set tune_mode=two_tone");
const QString kEin   = QStringLiteral("transmit set tune_mode=single_tone");
const QString kAn    = QStringLiteral("transmit tune 1");
const QString kAus   = QStringLiteral("transmit tune 0");
const QString kTaste = QStringLiteral("xmit 1");

/// Hauptfenster samt verbundener falscher Flex.
struct Stand
{
    FalscheMaschine radio;
    std::unique_ptr<MainWindow> fenster;
    RadioModel*  model{nullptr};
    TxApplet*    applet{nullptr};
    QPushButton* zwei{nullptr};
    QPushButton* tune{nullptr};

    bool aufbauen()
    {
        if (!radio.hoeren()) { return false; }
        fenster = std::make_unique<MainWindow>();
        model  = fenster->radioModelForTest();
        applet = fenster->findChild<TxApplet*>();
        if (!model || !applet) { return false; }
        zwei = applet->twoToneButton();
        const auto knoepfe = applet->findChildren<QPushButton*>();
        for (QPushButton* b : knoepfe) {
            if (b->accessibleName() == QStringLiteral("Tune carrier")) { tune = b; }
        }
        if (!zwei || !tune) { return false; }

        RadioInfo info;
        info.protocol   = ProtocolVersion::Flex;
        info.boardType  = HPSDRHW::Flex8400;
        info.name       = QStringLiteral("FLEX-8400 (Pruefstand)");
        info.macAddress = QStringLiteral("00:1C:2D:05:34:28");
        info.address    = QHostAddress(QHostAddress::LocalHost);
        info.port       = radio.port();
        model->connectToRadio(info);
        // Die Sendeverdrahtung des Fensters steht, sobald es der
        // Maschine die Sendescheibe genannt hat.
        return QTest::qWaitFor([this] {
            for (const QString& b : radio.befehle) {
                if (b.startsWith(QLatin1String("slice set "))
                    && b.endsWith(QLatin1String(" tx=1"))) { return true; }
            }
            return false;
        }, 15000);
    }

    /// Noch einmal an dieselbe Maschine.
    void verbindeNeu(const QString& mac = QStringLiteral("00:1C:2D:05:34:28"))
    {
        RadioInfo info;
        info.protocol   = ProtocolVersion::Flex;
        info.boardType  = HPSDRHW::Flex8400;
        info.name       = QStringLiteral("FLEX-8400 (Pruefstand)");
        info.macAddress = mac;
        info.address    = QHostAddress(QHostAddress::LocalHost);
        info.port       = radio.port();
        model->connectToRadio(info);
    }

    QPushButton* moxKnopf() const
    {
        const auto knoepfe = applet->findChildren<QPushButton*>();
        for (QPushButton* b : knoepfe) {
            if (b->accessibleName() == QStringLiteral("MOX transmit")) { return b; }
        }
        return nullptr;
    }

    /// Senden auf die verlangte Art beginnen und warten, bis es laeuft.
    bool sende(const QString& art)
    {
        QPushButton* knopf = art == QStringLiteral("MOX") ? moxKnopf()
                             : art == QStringLiteral("TUNE") ? tune : zwei;
        if (!knopf) { return false; }
        knopf->click();
        const QString erwartet = art == QStringLiteral("MOX") ? kTaste : kAn;
        if (!QTest::qWaitFor([this, erwartet] {
                return radio.stelle(erwartet) >= 0
                    && model->moxController()->isMox();
            }, 5000)) {
            return false;
        }
        radio.zustand(QStringLiteral("interlock state=TRANSMITTING reason= "
                                     "tx_allowed=1"));
        return QTest::qWaitFor([this] { return model->flexSendetGerade(); },
                               5000);
    }

    ~Stand()
    {
        if (model) { model->disconnectFromRadio(); }
        QTest::qWait(200);
    }
};

}  // namespace

class TestFlexZweitonKnopf : public QObject
{
    Q_OBJECT

private slots:
    void init() { AppSettings::instance().clear(); }

    // Erst der Modus, dann der Traeger — und keine Sprachtastung.
    void knopfStelltZweitonUndSendetMitTune()
    {
        Stand s;
        QVERIFY(s.aufbauen());
        s.zwei->click();

        QTRY_VERIFY(s.radio.stelle(kAn) >= 0);
        QVERIFY(s.radio.stelle(kZwei) >= 0);
        QVERIFY(s.radio.stelle(kZwei) < s.radio.stelle(kAn));
        QTRY_VERIFY(s.model->flexZweitonAktiv());
        QVERIFY(s.zwei->isChecked());
        QVERIFY(s.tune->isChecked());
        QTest::qWait(300);
        QCOMPARE(s.radio.stelle(kTaste), -1);

        s.zwei->click();
        QTRY_VERIFY(!s.model->flexZweitonAktiv());
    }

    // Knopf aus: erst den Traeger weg, dann zurueck auf einen Ton.
    void knopfAusBeendetBeides()
    {
        Stand s;
        QVERIFY(s.aufbauen());
        s.zwei->click();
        QTRY_VERIFY(s.model->flexZweitonAktiv());
        const int ab = int(s.radio.befehle.size());

        s.zwei->click();
        QTRY_VERIFY(s.radio.stelle(kEin, ab) >= 0);
        QVERIFY(s.radio.stelle(kAus, ab) >= 0);
        QVERIFY(s.radio.stelle(kAus, ab) < s.radio.stelle(kEin, ab));
        QCOMPARE(s.radio.stelle(kAn, ab), -1);
        QTRY_VERIFY(!s.zwei->isChecked());
        QTRY_VERIFY(!s.tune->isChecked());
        QTRY_VERIFY(!s.model->moxController()->isMox());
    }

    // Ein zweiter Klick, bevor die Maschine geantwortet hat, haelt an.
    void doppelklickHaeltAn()
    {
        Stand s;
        QVERIFY(s.aufbauen());
        s.zwei->click();
        s.zwei->click();
        QTRY_VERIFY(s.radio.stelle(kEin) >= 0);
        QTest::qWait(500);
        QVERIFY(s.radio.befehle.lastIndexOf(kAus) > s.radio.befehle.lastIndexOf(kAn));
        QVERIFY(!s.zwei->isChecked());
        QVERIFY(!s.tune->isChecked());
        QVERIFY(!s.model->transmitModel().isTune());
    }

    void tuneKnopfBeendetAuchDenModus()
    {
        Stand s;
        QVERIFY(s.aufbauen());
        s.zwei->click();
        QTRY_VERIFY(s.model->flexZweitonAktiv());
        const int ab = int(s.radio.befehle.size());

        s.tune->click();
        QTRY_VERIFY(s.radio.stelle(kEin, ab) >= 0);
        QVERIFY(s.radio.stelle(kAus, ab) < s.radio.stelle(kEin, ab));
        QTRY_VERIFY(!s.zwei->isChecked());
        QVERIFY(!s.tune->isChecked());
    }

    // Der SWR-Riegel loest den Traeger ueber flexAbstimmen(false),
    // ohne den TUNE-Knopf anzufassen.
    void riegelWegBeendetAlles()
    {
        Stand s;
        QVERIFY(s.aufbauen());
        s.zwei->click();
        QTRY_VERIFY(s.model->flexZweitonAktiv());
        const int ab = int(s.radio.befehle.size());

        s.model->flexAbstimmen(false);
        QTRY_VERIFY(s.radio.stelle(kEin, ab) >= 0);
        QTRY_VERIFY(!s.zwei->isChecked());
        QTRY_VERIFY(!s.tune->isChecked());
        QTRY_VERIFY(!s.model->moxController()->isMox());
        QCOMPARE(s.radio.stelle(kAn, ab), -1);
    }

    void maschineBeendetSelbst()
    {
        Stand s;
        QVERIFY(s.aufbauen());
        s.zwei->click();
        QTRY_VERIFY(s.model->flexZweitonAktiv());
        const int ab = int(s.radio.befehle.size());

        s.radio.beendetTraegerSelbst();
        QTRY_VERIFY(s.radio.stelle(kEin, ab) >= 0);
        QTRY_VERIFY(!s.zwei->isChecked());
        QTRY_VERIFY(!s.tune->isChecked());
        QTRY_VERIFY(!s.model->moxController()->isMox());
        QCOMPARE(s.radio.stelle(kAn, ab), -1);
    }

    // Sagt die Maschine nein, wird NICHTS gesendet — auch nicht
    // ersatzweise die Sprachtaste.
    void verriegelungSagtNein()
    {
        Stand s;
        s.radio.sperrt = true;
        QVERIFY(s.aufbauen());
        // `flexDarfSenden` steht schon vor der ersten Meldung auf
        // false; erst die Meldung selbst macht daraus ein Nein. Darum
        // warten, bis die Zustandszeilen durch sind.
        QTest::qWait(700);
        QVERIFY(!s.model->flexDarfSenden());
        QSignalSpy umgelegt(s.model->moxController(),
                            &MoxController::hardwareFlipped);
        s.zwei->click();
        QTest::qWait(600);

        QCOMPARE(s.radio.stelle(kAn), -1);
        QCOMPARE(s.radio.stelle(kTaste), -1);
        // MOX faengt gar nicht erst an.
        QCOMPARE(int(umgelegt.count()), 0);
        QVERIFY(s.radio.befehle.lastIndexOf(kEin)
                >= s.radio.befehle.lastIndexOf(kZwei));
        QVERIFY(!s.zwei->isChecked());
        QVERIFY(!s.tune->isChecked());
        QVERIFY(!s.model->moxController()->isMox());
        QVERIFY(!s.model->transmitModel().isTune());
    }

    // Waehrend schon TUNE laeuft, schaltet der Knopf nichts um.
    void waehrendTuneBleibtErAus()
    {
        Stand s;
        QVERIFY(s.aufbauen());
        s.tune->click();
        QTRY_VERIFY(s.radio.stelle(kAn) >= 0);
        QTest::qWait(200);

        s.zwei->click();
        QTest::qWait(300);
        QCOMPARE(s.radio.stelle(kZwei), -1);
        QVERIFY(!s.zwei->isChecked());
        QVERIFY(s.tune->isChecked());
        s.tune->click();
        QTest::qWait(300);
    }

    // An der Maschine selbst gestarteter Zweiton: der Knopf zeigt ihn
    // und beendet ihn.
    void zeigtZweitonDerMaschine()
    {
        Stand s;
        QVERIFY(s.aufbauen());
        s.radio.zustand(QStringLiteral("transmit tune=1 tune_mode=two_tone"));
        QTRY_VERIFY(s.zwei->isChecked());
        const int ab = int(s.radio.befehle.size());

        s.zwei->click();
        QTRY_VERIFY(s.radio.stelle(kEin, ab) >= 0);
        QVERIFY(s.radio.stelle(kAus, ab) >= 0);
        QTRY_VERIFY(!s.zwei->isChecked());
        QCOMPARE(s.radio.stelle(kAn), -1);
    }

    void trennenRaeumtAuf()
    {
        Stand s;
        QVERIFY(s.aufbauen());
        s.zwei->click();
        QTRY_VERIFY(s.model->flexZweitonAktiv());
        const int ab = int(s.radio.befehle.size());

        s.model->disconnectFromRadio();
        QTRY_VERIFY(s.radio.stelle(kEin, ab) >= 0);
        QVERIFY(s.radio.stelle(kAus, ab) >= 0);
        QTRY_VERIFY(!s.zwei->isChecked());
    }

    // 2026-11-30 (Fehlerdurchsicht): MOX aus beendete an der Flex weder
    // TUNE noch den Zweiton -- `xmit 0` haelt keinen Abstimmtraeger an.
    void moxAusBeendetDenTraeger_data()
    {
        QTest::addColumn<bool>("zweiton");
        QTest::addColumn<bool>("ueberKnopf");
        QTest::newRow("TUNE, MOX-Knopf") << false << true;
        QTest::newRow("2-Tone, MOX-Knopf") << true << true;
        // Taste und "Hold to talk" gehen ueber RadioModel::setMox.
        QTest::newRow("TUNE, Taste") << false << false;
        QTest::newRow("2-Tone, Taste") << true << false;
    }

    void moxAusBeendetDenTraeger()
    {
        QFETCH(bool, zweiton);
        QFETCH(bool, ueberKnopf);
        Stand s;
        QVERIFY(s.aufbauen());
        QPushButton* mox = nullptr;
        const auto knoepfe = s.applet->findChildren<QPushButton*>();
        for (QPushButton* b : knoepfe) {
            if (b->accessibleName() == QStringLiteral("MOX transmit")) { mox = b; }
        }
        QVERIFY(mox);

        (zweiton ? s.zwei : s.tune)->click();
        QTRY_VERIFY(s.radio.stelle(kAn) >= 0);
        QTRY_VERIFY(s.model->moxController()->isMox());
        QTRY_VERIFY(mox->isChecked());
        const int ab = int(s.radio.befehle.size());

        if (ueberKnopf) {
            mox->click();
        } else {
            s.model->setMox(false);
        }
        QTRY_VERIFY(s.radio.stelle(kAus, ab) >= 0);
        if (zweiton) { QTRY_VERIFY(s.radio.stelle(kEin, ab) >= 0); }
        QTRY_VERIFY(!s.model->transmitModel().isTune());
        QTRY_VERIFY(!s.tune->isChecked());
        QTRY_VERIFY(!s.zwei->isChecked());
        QTest::qWait(300);
        QCOMPARE(s.radio.stelle(kAn, ab), -1);        // kein neuer Traeger
        QVERIFY(!s.model->moxController()->isMox());

        // Danach geht TUNE wieder ganz normal.
        const int neu = int(s.radio.befehle.size());
        s.tune->click();
        QTRY_VERIFY(s.radio.stelle(kAn, neu) >= 0);
        QTest::qWait(200);
        QCOMPARE(s.radio.stelle(kAus, neu), -1);
        QVERIFY(s.tune->isChecked());
        s.tune->click();
        QTRY_VERIFY(s.radio.stelle(kAus, neu) >= 0);
    }

    // 2026-11-30 (Fehlerdurchsicht): riss die Verbindung beim Senden,
    // blieb das Programm auf „sendet“, und nach dem Neuverbinden konnte
    // TUNE zwei Toene senden.
    void abrissRaeumtDenSendezustandAuf_data()
    {
        QTest::addColumn<QString>("art");
        QTest::newRow("TUNE") << QStringLiteral("TUNE");
        QTest::newRow("2-Tone") << QStringLiteral("2-Tone");
        QTest::newRow("MOX") << QStringLiteral("MOX");
    }

    void abrissRaeumtDenSendezustandAuf()
    {
        QFETCH(QString, art);
        Stand s;
        QVERIFY(s.aufbauen());
        QVERIFY(s.sende(art));

        s.radio.reisstAb();
        QTRY_VERIFY(!s.model->moxController()->isMox());
        QTRY_VERIFY(!s.model->transmitModel().isTune());
        QTRY_VERIFY(!s.model->flexSendetGerade());
        QTRY_VERIFY(!s.moxKnopf()->isChecked());
        QVERIFY(!s.tune->isChecked());
        QVERIFY(!s.zwei->isChecked());

        // Beim Wiedersehen wird nachgeholt, was nicht mehr hinausging.
        const int ab = int(s.radio.befehle.size());
        s.verbindeNeu();
        QTRY_VERIFY_WITH_TIMEOUT(s.radio.stelle(kAus, ab) >= 0, 15000);
        QTRY_VERIFY(s.radio.stelle(QStringLiteral("xmit 0"), ab) >= 0);
        if (art == QStringLiteral("2-Tone")) {
            QTRY_VERIFY(s.radio.stelle(kEin, ab) >= 0);
        }
        QCOMPARE(s.radio.stelle(kAn, ab), -1);
        QCOMPARE(s.radio.stelle(kTaste, ab), -1);
    }

    // Absichtlich trennen waehrend des Sendens: erst loesen, dann gehen.
    void trennenBeimSendenLoestZuerst_data()
    {
        QTest::addColumn<QString>("art");
        QTest::newRow("TUNE") << QStringLiteral("TUNE");
        QTest::newRow("MOX") << QStringLiteral("MOX");
    }

    void trennenBeimSendenLoestZuerst()
    {
        QFETCH(QString, art);
        Stand s;
        QVERIFY(s.aufbauen());
        QVERIFY(s.sende(art));
        const int ab = int(s.radio.befehle.size());

        s.model->disconnectFromRadio();
        const QString ende = art == QStringLiteral("MOX")
                                 ? QStringLiteral("xmit 0") : kAus;
        QTRY_VERIFY(s.radio.stelle(ende, ab) >= 0);
        QTRY_VERIFY(!s.model->moxController()->isMox());
        QVERIFY(!s.model->transmitModel().isTune());
        QVERIFY(!s.model->flexSendetGerade());
        QTRY_VERIFY(!s.moxKnopf()->isChecked());
        QVERIFY(!s.tune->isChecked());
    }

    // Nachgeholt wird nur an derselben Maschine: an einer anderen koennte
    // gerade jemand senden.
    void anEinerAnderenMaschineWirdNichtsNachgeholt()
    {
        Stand s;
        QVERIFY(s.aufbauen());
        QVERIFY(s.sende(QStringLiteral("TUNE")));
        s.radio.reisstAb();
        QTRY_VERIFY(!s.model->transmitModel().isTune());
        const int ab = int(s.radio.befehle.size());
        s.verbindeNeu(QStringLiteral("00:1C:2D:99:99:99"));
        QTRY_VERIFY_WITH_TIMEOUT(s.radio.stelle(QStringLiteral("slice list"), ab) >= 0,
                                 15000);
        QTest::qWait(800);
        QCOMPARE(s.radio.stelle(kAus, ab), -1);
        QCOMPARE(s.radio.stelle(QStringLiteral("xmit 0"), ab), -1);
    }

    // Beim Beenden laeuft keine Ereignisschleife mehr: was zuletzt
    // geschickt wurde, muss trotzdem hinaus.
    void dasLetzteWortGehtVorDemAbraeumenHinaus()
    {
        FalscheMaschine radio;
        QVERIFY(radio.hoeren());
        auto verbindung = std::make_unique<FlexRadioConnection>();
        verbindung->connectToRadio(QHostAddress(QHostAddress::LocalHost),
                                   radio.port());
        QTRY_VERIFY(radio.stelle(QStringLiteral("slice list")) >= 0
                    || !radio.befehle.isEmpty());
        QTest::qWait(300);
        const int ab = int(radio.befehle.size());
        verbindung->sendCommand(QStringLiteral("xmit 0"));
        verbindung->disconnectFromRadio();
        verbindung.reset();
        QTRY_VERIFY(radio.stelle(QStringLiteral("xmit 0"), ab) >= 0);
    }

    // Wer nicht sendet, bekommt beim Neuverbinden nichts Zusaetzliches.
    void abrissImEmpfangHoltNichtsNach()
    {
        Stand s;
        QVERIFY(s.aufbauen());
        s.radio.reisstAb();
        QTest::qWait(300);
        const int ab = int(s.radio.befehle.size());
        s.verbindeNeu();
        QTRY_VERIFY_WITH_TIMEOUT(s.radio.stelle(QStringLiteral("slice list"), ab) >= 0,
                                 15000);
        QTest::qWait(800);
        QCOMPARE(s.radio.stelle(kAus, ab), -1);
        QCOMPARE(s.radio.stelle(QStringLiteral("xmit 0"), ab), -1);
    }

    // 2026-11-30 (Fehlerdurchsicht): der SWR-Riegel loeste an der Maschine,
    // TUNE und MOX blieben im Programm an.
    void riegelBruchLoestAuchDieKnoepfe_data()
    {
        QTest::addColumn<QString>("art");
        QTest::newRow("TUNE") << QStringLiteral("TUNE");
        QTest::newRow("MOX") << QStringLiteral("MOX");
    }

    void riegelBruchLoestAuchDieKnoepfe()
    {
        QFETCH(QString, art);
        Stand s;
        QVERIFY(s.aufbauen());
        s.radio.zustand(QStringLiteral(
            "meter 1.src=TX-#1.num=1#1.nam=FWDPWR#1.unit=dBm#"
            "2.src=TX-#2.num=2#2.nam=SWR#2.unit=SWR#"));
        QVERIFY(s.sende(art));
        auto* strom = s.model->findChild<FlexVitaStream*>();
        QVERIFY(strom);
        const int ab = int(s.radio.befehle.size());
        // 10 W voraus (40 dBm) bei Stehwelle 5, beides mal 128.
        const QByteArray schlecht = messwerte({{1, 40 * 128}, {2, 5 * 128}});
        for (int i = 0; i < 40 && s.model->moxController()->isMox(); ++i) {
            strom->ingestDatagramForTesting(schlecht);
            QTest::qWait(50);
        }
        const QString ende = art == QStringLiteral("MOX")
                                 ? QStringLiteral("xmit 0") : kAus;
        QTRY_VERIFY(s.radio.stelle(ende, ab) >= 0);
        QTRY_VERIFY(!s.model->moxController()->isMox());
        QTRY_VERIFY(!s.model->transmitModel().isTune());
        QTRY_VERIFY(!s.moxKnopf()->isChecked());
        QVERIFY(!s.tune->isChecked());
        QCOMPARE(s.radio.stelle(kAn, ab), -1);
        QCOMPARE(s.radio.stelle(kTaste, ab), -1);
    }

    // 2026-12-07: die ANT1-Sperre pruefte nur den Beginn. Ein Bandwechsel
    // mitten in der Sendung (oder ein Taster an der Maschine) kam durch.
    void ant1SperreBrichtAuchEineLaufendeSendung_data()
    {
        QTest::addColumn<QString>("art");
        QTest::newRow("TUNE") << QStringLiteral("TUNE");
        QTest::newRow("MOX") << QStringLiteral("MOX");
    }

    void ant1SperreBrichtAuchEineLaufendeSendung()
    {
        QFETCH(QString, art);
        RadioModel::setFlexAnt1SperrBaender({QStringLiteral("80m")});
        Stand s;
        QVERIFY(s.aufbauen());
        s.model->activeSlice()->setTxAntenna(QStringLiteral("ANT1"));
        s.radio.zustand(QStringLiteral(
            "meter 1.src=TX-#1.num=1#1.nam=FWDPWR#1.unit=dBm#"));
        QVERIFY(s.sende(art));
        auto* strom = s.model->findChild<FlexVitaStream*>();
        QVERIFY(strom);
        const int ab = int(s.radio.befehle.size());
        // Auf 20 m laeuft die Sendung weiter.
        strom->ingestDatagramForTesting(messwerte({{1, 40 * 128}}));
        QTest::qWait(200);
        QVERIFY(s.model->moxController()->isMox());

        s.radio.zustand(QStringLiteral("slice 0 RF_frequency=3.700000"));
        QTRY_VERIFY(std::abs(s.model->activeSlice()->frequency() - 3.7e6) < 10.0);
        s.model->activeSlice()->setTxAntenna(QStringLiteral("ANT1"));
        QSignalSpy gemeldet(s.model, &RadioModel::flexAnt1Gesperrt);
        strom->ingestDatagramForTesting(messwerte({{1, 40 * 128}}));
        QTRY_VERIFY(gemeldet.count() >= 1);
        const QString ende = art == QStringLiteral("MOX")
                                 ? QStringLiteral("xmit 0") : kAus;
        QTRY_VERIFY(s.radio.stelle(ende, ab) >= 0);
        QTRY_VERIFY(!s.model->moxController()->isMox());
        QTRY_VERIFY(!s.model->transmitModel().isTune());
    }

    // Die Anzeige darf nicht zwischen Rechnung und zu kleinem
    // Geraetewert wechseln.
    void swrBleibtBeiDerRechnung()
    {
        Stand s;
        QVERIFY(s.aufbauen());
        s.radio.zustand(QStringLiteral(
            "meter 1.src=TX-#1.num=1#1.nam=FWDPWR#1.unit=dBm#"
            "2.src=TX-#2.num=2#2.nam=SWR#2.unit=SWR#"
            "3.src=TX-#3.num=3#3.nam=REFPWR#3.unit=dBm#"));
        QVERIFY(s.sende(QStringLiteral("MOX")));
        auto* strom = s.model->findChild<FlexVitaStream*>();
        QVERIFY(strom);
        // 33 dBm vor, 19 dBm zurueck: Stehwelle rund 1,50.
        strom->ingestDatagramForTesting(
            messwerte({{1, 33 * 128}, {3, 19 * 128}}));
        QTRY_VERIFY(std::abs(s.model->radioStatus().swrRatio() - 1.50) < 0.02);
        // Danach ein Paket nur mit dem Geraetewert 1,0.
        strom->ingestDatagramForTesting(messwerte({{2, 1 * 128}}));
        QTest::qWait(200);
        QVERIFY(std::abs(s.model->radioStatus().swrRatio() - 1.50) < 0.02);
    }

    // 2026-12-10: der SWR-Sweep lehnte an der Flex mit „Not connected" ab.
    // Traeger an, Sendescheibe schrittweise verstellen, Watt-Paare messen.
    void swrSweepAnDerFlex_data()
    {
        QTest::addColumn<int>("rueckDbm");   // Ruecklauf bei 33 dBm Vorlauf
        QTest::addColumn<bool>("ganz");
        QTest::newRow("gute Antenne") << 19 << true;   // SWR 1,5
        QTest::newRow("SWR ueber der Grenze") << 30 << false;  // SWR 5,8
    }

    void swrSweepAnDerFlex()
    {
        QFETCH(int, rueckDbm);
        QFETCH(bool, ganz);
        Stand s;
        QVERIFY(s.aufbauen());
        s.radio.zustand(QStringLiteral(
            "meter 1.src=TX-#1.num=1#1.nam=FWDPWR#1.unit=dBm#"
            "3.src=TX-#3.num=3#3.nam=REFPWR#3.unit=dBm#"));
        QTest::qWait(200);
        auto* strom = s.model->findChild<FlexVitaStream*>();
        QVERIFY(strom);
        SwrSweepController* sweep = s.model->swrSweepController();
        QVERIFY(sweep);
        const double vorher = s.model->activeSlice()->frequency();

        QTimer messen;
        connect(&messen, &QTimer::timeout, this, [&] {
            if (!s.model->transmitModel().isTune()) { return; }
            strom->ingestDatagramForTesting(messwerte(
                {{1, 33 * 128}, {3, qint16(rueckDbm * 128)}}));
        });
        messen.start(40);

        SwrSweepResult ergebnis;
        bool fertig = false;
        connect(sweep, &SwrSweepController::sweepFinished, this,
                [&](const SwrSweepResult& r) { ergebnis = r; fertig = true; });
        QString grund;
        connect(sweep, &SwrSweepController::reasonChanged, this,
                [&](const QString& r) { grund = r; });
        SwrSweepPlan plan = SwrSweepPlan::forBand(Band::Band20m);
        plan.points = SwrSweepPlan::kMinPoints;
        const int ab = int(s.radio.befehle.size());
        QVERIFY2(sweep->startSweep(plan), qPrintable(grund));
        QTRY_VERIFY_WITH_TIMEOUT(fertig, 30000);

        QVERIFY(s.radio.stelle(kAn, ab) >= 0);
        QTRY_VERIFY(s.radio.stelle(kAus, ab) >= 0);
        QCOMPARE(ergebnis.completed, ganz);
        if (ganz) {
            QCOMPARE(ergebnis.validPoints(), plan.points);
            QVERIFY(std::abs(ergebnis.minSwr() - 1.50) < 0.03);
            int verstellt = 0;
            for (int i = ab; i < s.radio.befehle.size(); ++i) {
                if (s.radio.befehle[i].startsWith(QLatin1String("slice tune 0 "))) {
                    ++verstellt;
                    // Nie auf den Bandrand selbst (TX_FAULT am Geraet).
                    const double mhz = s.radio.befehle[i]
                        .section(QLatin1Char(' '), 3, 3).toDouble();
                    if (std::abs(mhz * 1.0e6 - vorher) > 10.0) {
                        QVERIFY2(mhz >= 14.0049 && mhz <= 14.3451,
                                 qPrintable(s.radio.befehle[i]));
                    }
                }
            }
            QVERIFY2(verstellt >= plan.points, qPrintable(QString::number(verstellt)));
        } else {
            QVERIFY2(ergebnis.abortReason.contains(QStringLiteral("SWR")),
                     qPrintable(ergebnis.abortReason));
        }
        QTRY_VERIFY(!s.model->transmitModel().isTune());
        QTRY_VERIFY(std::abs(s.model->activeSlice()->frequency() - vorher) < 10.0);
    }

    void swrSweepAufGesperrtemAnt1SendetNicht()
    {
        RadioModel::setFlexAnt1SperrBaender({QStringLiteral("20m")});
        Stand s;
        QVERIFY(s.aufbauen());
        s.model->activeSlice()->setTxAntenna(QStringLiteral("ANT1"));
        SwrSweepController* sweep = s.model->swrSweepController();
        const int ab = int(s.radio.befehle.size());
        SwrSweepPlan plan = SwrSweepPlan::forBand(Band::Band20m);
        plan.points = SwrSweepPlan::kMinPoints;
        QVERIFY(!sweep->startSweep(plan));
        QTest::qWait(300);
        QCOMPARE(s.radio.stelle(kAn, ab), -1);
    }

    // TUNE ging an der Flex hinaus, BEVOR die Sperren des MoxControllers
    // gefragt waren; das Nein kam erst danach.
    void eineSperreHaeltTuneVorDemSendenAuf_data()
    {
        QTest::addColumn<QString>("sperre");
        QTest::addColumn<bool>("zweiton");
        QTest::newRow("Verstaerker, TUNE") << QStringLiteral("amp") << false;
        QTest::newRow("Verstaerker, 2-Tone") << QStringLiteral("amp") << true;
        QTest::newRow("Bandplan, TUNE") << QStringLiteral("band") << false;
        QTest::newRow("Bandplan, 2-Tone") << QStringLiteral("band") << true;
    }

    void eineSperreHaeltTuneVorDemSendenAuf()
    {
        QFETCH(QString, sperre);
        QFETCH(bool, zweiton);
        Stand s;
        QVERIFY(s.aufbauen());
        const bool band = sperre == QStringLiteral("band");
        if (band) {
            s.radio.zustand(QStringLiteral("slice 0 RF_frequency=13.500000"));
            QTRY_VERIFY(s.model->activeSlice()
                        && std::abs(s.model->activeSlice()->frequency() - 13.5e6) < 10.0);
        } else {
            s.model->txInterlockPolicy()->setMode(TxInterlockPolicy::Block);
            s.model->moxController()->onAmpStateChanged(true, false);
        }
        const int ab = int(s.radio.befehle.size());

        // Der TUNE-Schalter der unteren Leiste ging beim fruehen Nein nicht
        // zurueck: er hoerte nur auf manualMoxChanged.
        QPushButton* leiste = nullptr;
        const auto schalter = s.fenster->findChildren<TxSwitch*>();
        for (TxSwitch* sw : schalter) {
            if (sw->kind() == TxSwitch::Kind::Tune) { leiste = sw->button(); }
        }
        QVERIFY(leiste);
        if (!zweiton) {
            leiste->click();
            QTest::qWait(200);
            QVERIFY(!leiste->isChecked());
            QCOMPARE(leiste->text(), QStringLiteral("TUNE"));
            QCOMPARE(s.radio.stelle(kAn, ab), -1);
        }

        (zweiton ? s.zwei : s.tune)->click();
        QTest::qWait(500);
        QCOMPARE(s.radio.stelle(kAn, ab), -1);
        QCOMPARE(s.radio.stelle(kTaste, ab), -1);
        QVERIFY(!s.model->transmitModel().isTune());
        QVERIFY(!s.model->moxController()->isMox());
        QVERIFY(!s.tune->isChecked());
        QVERIFY(!s.zwei->isChecked());
        if (zweiton) {
            QVERIFY(s.radio.befehle.lastIndexOf(kEin)
                    >= s.radio.befehle.lastIndexOf(kZwei));
        }

        // Ohne Sperre geht TUNE wie immer -- im Bandplan auch in CW.
        if (band) {
            s.radio.zustand(QStringLiteral(
                "slice 0 RF_frequency=14.030000 mode=CW"));
            QTRY_VERIFY(std::abs(s.model->activeSlice()->frequency() - 14.03e6) < 10.0);
        } else {
            s.model->moxController()->onAmpStateChanged(true, true);
        }
        const int neu = int(s.radio.befehle.size());
        s.tune->click();
        QTRY_VERIFY(s.radio.stelle(kAn, neu) >= 0);
        QTest::qWait(200);
        QVERIFY(s.tune->isChecked());
        s.tune->click();
        QTRY_VERIFY(s.radio.stelle(kAus, neu) >= 0);
    }

    // 2026-12-01 (Betreiber: „Ja, einbauen“): Longpath prueft den Bandplan
    // jetzt auch an der Flex -- die Frequenz, nicht die Betriebsart: AM, FM
    // und CW macht die Maschine selbst.
    void derBandplanGiltAuchAnDerFlex_data()
    {
        QTest::addColumn<QString>("region");
        QTest::addColumn<double>("mhz");
        QTest::addColumn<QString>("betriebsart");
        QTest::addColumn<bool>("darf");
        const auto z = [](const char* name, const char* region, double mhz,
                          const char* art, bool darf) {
            QTest::newRow(name) << QString::fromLatin1(region) << mhz
                                << QString::fromLatin1(art) << darf;
        };
        z("20 m SSB", "Europe", 14.200, "USB", true);
        z("20 m CW", "Europe", 14.030, "CW", true);
        z("10 m AM", "Europe", 29.000, "AM", true);
        z("10 m FM", "Europe", 29.600, "FM", true);
        z("40 m Daten", "Europe", 7.074, "DIGU", true);
        z("60 m WRC-15", "Europe", 5.357, "USB", true);
        z("2 m", "Europe", 144.300, "USB", true);
        z("40 m ueber 7,2 in Europa", "Europe", 7.250, "LSB", false);
        z("ausserhalb jedes Bandes", "Europe", 13.500, "USB", false);
        z("40 m ueber 7,2 in den USA", "United States", 7.250, "LSB", true);
        z("ohne Region: engster Plan", "", 7.250, "LSB", false);
        z("ohne Region: ueberall erlaubt", "", 14.200, "USB", true);
    }

    void derBandplanGiltAuchAnDerFlex()
    {
        QFETCH(QString, region);
        QFETCH(double, mhz);
        QFETCH(QString, betriebsart);
        QFETCH(bool, darf);
        if (!region.isEmpty()) {
            AppSettings::instance().setValue(QStringLiteral("Region"), region);
        }
        Stand s;
        QVERIFY(s.aufbauen());
        s.radio.zustand(QStringLiteral("slice 0 RF_frequency=%1 mode=%2")
                            .arg(mhz, 0, 'f', 6).arg(betriebsart));
        QTRY_VERIFY(s.model->activeSlice()
                    && std::abs(s.model->activeSlice()->frequency() - mhz * 1.0e6) < 10.0);
        // Hier geht es um den Bandplan, nicht um die Antenne. ANT1 darf auf
        // 160/80/60 m nie senden (2026-12-06, tst_ant1_sperre); die Zeile
        // "60 m WRC-15" haette sonst an der Antenne scheitern muessen und
        // nicht am Bandplan.
        s.model->activeSlice()->setTxAntenna(QStringLiteral("ANT2"));

        for (const QString& art : {QStringLiteral("MOX"), QStringLiteral("TUNE")}) {
            QPushButton* knopf = art == QStringLiteral("MOX") ? s.moxKnopf() : s.tune;
            QVERIFY(knopf);
            const QString befehl = art == QStringLiteral("MOX") ? kTaste : kAn;
            const int ab = int(s.radio.befehle.size());
            knopf->click();
            if (darf) {
                QTRY_VERIFY2(s.radio.stelle(befehl, ab) >= 0, qPrintable(art));
                QTRY_VERIFY(s.model->moxController()->isMox());
                QTest::qWait(150);
                knopf->click();
                QTRY_VERIFY(!s.model->moxController()->isMox());
                QTRY_VERIFY(!s.model->transmitModel().isTune());
                QTest::qWait(300);
            } else {
                QTest::qWait(400);
                QVERIFY2(s.radio.stelle(befehl, ab) < 0, qPrintable(art));
                QVERIFY(!s.model->moxController()->isMox());
                QVERIFY(!s.model->transmitModel().isTune());
                QVERIFY2(!knopf->isChecked(), qPrintable(art));
                if (art == QStringLiteral("MOX")) {
                    // Auch der Schalter der unteren Leiste.
                    const auto schalter = s.fenster->findChildren<TxSwitch*>();
                    for (TxSwitch* sw : schalter) {
                        if (sw->kind() != TxSwitch::Kind::Mox) { continue; }
                        sw->button()->click();
                        QTest::qWait(200);
                        QVERIFY(!sw->button()->isChecked());
                        QVERIFY(s.radio.stelle(kTaste, ab) < 0);
                    }
                }
            }
        }
    }

    // Geprueft wird die Scheibe, auf der die Flex sendet -- nicht eine
    // andere, die gerade den Sendemerker traegt.
    void geprueftWirdDieSendescheibeDerFlex()
    {
        AppSettings::instance().setValue(QStringLiteral("Region"),
                                         QStringLiteral("Europe"));
        Stand s;
        QVERIFY(s.aufbauen());
        const int andere = s.model->addSlice(QString(), true);
        QVERIFY(andere > 0);
        s.model->sliceById(andere)->setFrequency(13.5e6);
        s.model->requestTxHandoffToSlice(andere);
        const int ab = int(s.radio.befehle.size());
        s.tune->click();
        QTRY_VERIFY(s.radio.stelle(kAn, ab) >= 0);
        QTest::qWait(150);
        s.tune->click();
        QTRY_VERIFY(!s.model->transmitModel().isTune());
    }

    // Der Haken im Setup zeigt den GESTELLTEN Modus: nach TUNE aus
    // bleibt er stehen, denn die Maschine bleibt auf Zweiton.
    void setupHakenBleibtNachTune()
    {
        Stand s;
        QVERIFY(s.aufbauen());
        TestTwoTonePage seite(s.model);
        QCheckBox* haken = nullptr;
        const auto kaesten = seite.findChildren<QCheckBox*>();
        for (QCheckBox* k : kaesten) {
            if (k->text().contains(QStringLiteral("own two-tone"))) { haken = k; }
        }
        QVERIFY(haken);
        haken->click();
        QTRY_VERIFY(s.radio.stelle(kZwei) >= 0);

        s.tune->click();
        QTRY_VERIFY(s.model->flexZweitonAktiv());
        s.tune->click();
        QTRY_VERIFY(!s.model->flexZweitonAktiv());
        QTest::qWait(200);

        QVERIFY(haken->isChecked());
        QVERIFY(!s.zwei->isChecked());
        // Vom Haken gestellt, also nimmt ihn TUNE nicht zurueck.
        QCOMPARE(s.radio.stelle(kEin), -1);
    }
};

QTEST_MAIN(TestFlexZweitonKnopf)
#include "tst_flex_zweiton_knopf.moc"
