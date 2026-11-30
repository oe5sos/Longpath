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

#include "core/AppSettings.h"
#include "core/FlexRadioDiscovery.h"
#include "core/MoxController.h"
#include "gui/MainWindow.h"
#include "gui/applets/TxApplet.h"
#include "gui/setup/TestTwoTonePage.h"
#include "models/RadioModel.h"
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
    void verbindeNeu()
    {
        RadioInfo info;
        info.protocol   = ProtocolVersion::Flex;
        info.boardType  = HPSDRHW::Flex8400;
        info.name       = QStringLiteral("FLEX-8400 (Pruefstand)");
        info.macAddress = QStringLiteral("00:1C:2D:05:34:28");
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
