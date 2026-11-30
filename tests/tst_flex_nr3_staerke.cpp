// SPDX-License-Identifier: GPL-3.0-or-later
// no-port-check: Longpath-eigener Prueflauf, kein Port.
// =================================================================
// tests/tst_flex_nr3_staerke.cpp  (Longpath)
// =================================================================
//
// Betreiber 2026-11-30: „nr3 funktioniert gar nicht richtig, da hoert
// man absolut gar nichts". An der Flex lief NR3 fest mit vollem Anteil,
// und der sichtbare Staerkeregler gehoerte der Maschine -- er tat
// nichts. Jetzt hat NR3 einen eigenen Anteil.
//
// Echtes Hauptfenster (nur dort ist der NR-Weg zur Flex verdrahtet),
// am anderen Ende eine falsche Maschine auf 127.0.0.1. Es sendet nichts.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-30 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest/QtTest>

#include <QLabel>
#include <QSlider>
#include <QTcpServer>
#include <QTcpSocket>

#include <cmath>
#include <random>
#include <vector>

#include "core/AppSettings.h"
#include "core/AudioEngine.h"
#include "core/ExternalAudioNr.h"
#include "core/FlexRadioDiscovery.h"
#include "gui/MainWindow.h"
#include "gui/widgets/DspParamPopup.h"
#include "gui/widgets/DspQuickPopups.h"
#include "models/Band.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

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

/// Hauptfenster samt verbundener falscher Flex.
struct Stand
{
    FalscheMaschine radio;
    std::unique_ptr<MainWindow> fenster;
    RadioModel* model{nullptr};

    bool aufbauen()
    {
        if (!radio.hoeren()) { return false; }
        fenster = std::make_unique<MainWindow>();
        model = fenster->radioModelForTest();
        if (!model) { return false; }
        RadioInfo info;
        info.protocol   = ProtocolVersion::Flex;
        info.boardType  = HPSDRHW::Flex8400;
        info.name       = QStringLiteral("FLEX-8400 (Pruefstand)");
        info.macAddress = QStringLiteral("00:1C:2D:05:34:28");
        info.address    = QHostAddress(QHostAddress::LocalHost);
        info.port       = radio.port();
        model->connectToRadio(info);
        return QTest::qWaitFor([this] {
            for (const QString& b : radio.befehle) {
                if (b.startsWith(QLatin1String("slice set "))
                    && b.endsWith(QLatin1String(" tx=1"))) { return true; }
            }
            return false;
        }, 15000);
    }

    ~Stand()
    {
        if (model) { model->disconnectFromRadio(); }
        QTest::qWait(200);
    }
};

DspParamPopup* offenesPopup()
{
    const auto alle = QApplication::topLevelWidgets();
    for (QWidget* w : alle) {
        if (auto* p = qobject_cast<DspParamPopup*>(w); p && p->isVisible()) {
            return p;
        }
    }
    return nullptr;
}

}  // namespace

class TestFlexNr3Staerke : public QObject
{
    Q_OBJECT

private slots:
    void init() { AppSettings::instance().clear(); }

    // Der Regler erreicht den Rechenzweig, und nur bei NR3.
    void anteilErreichtDenRechner()
    {
        Stand s;
        QVERIFY(s.aufbauen());
        SliceModel* scheibe = s.model->activeSlice();
        QVERIFY(scheibe);
        AudioEngine* ton = s.model->audioEngine();
        QVERIFY(ton);
        const int id = scheibe->sliceIndex();

        scheibe->setActiveNr(NrSlot::NR3);
        QTRY_COMPARE(ton->externalAudioNrAmountForTest(id), 0.7f);
        QTest::qWait(300);
        const int befehle = int(s.radio.befehle.size());

        scheibe->setNr3Strength(40);
        QCOMPARE(ton->externalAudioNrAmountForTest(id), 0.4f);
        QTest::qWait(300);
        // Rein am Rechner: an die Maschine geht dafuer nichts.
        for (int i = befehle; i < s.radio.befehle.size(); ++i) {
            QVERIFY2(!s.radio.befehle.at(i).contains(QLatin1String("nr")),
                     qPrintable(s.radio.befehle.at(i)));
        }

        scheibe->setActiveNr(NrSlot::NR2);
        QTRY_COMPARE(ton->externalAudioNrAmountForTest(id), 1.0f);
        scheibe->setNr3Strength(55);
        QCOMPARE(ton->externalAudioNrAmountForTest(id), 1.0f);
        scheibe->setActiveNr(NrSlot::NR3);
        QTRY_COMPARE(ton->externalAudioNrAmountForTest(id), 0.55f);
    }

    // Rechtsklick auf NR3 an der Flex: der Regler stellt NR3, nicht die
    // Minderung der Maschine.
    void reglerImPopup()
    {
        SliceModel scheibe(0);
        QWidget eltern;
        DspQuickPopup::showFor(&eltern, &scheibe, NrSlot::NR3, QPoint(100, 100),
                               {}, QStringLiteral("rnnoise"));
        DspParamPopup* p = offenesPopup();
        QVERIFY(p);
        QSlider* regler = p->findChild<QSlider*>();
        QVERIFY(regler);
        QCOMPARE(regler->value(), 70);
        const int maschine = scheibe.flexNrLevel();
        regler->setValue(30);
        QCOMPARE(scheibe.nr3Strength(), 30);
        QCOMPARE(scheibe.flexNrLevel(), maschine);
        p->close();
    }

    void anteilBleibtGespeichert()
    {
        SliceModel eine(0);
        eine.setNr3Strength(35);
        eine.saveToSettings(Band::Band40m);
        SliceModel andere(0);
        andere.restoreFromSettings(Band::Band40m);
        QCOMPARE(andere.nr3Strength(), 35);
    }

    // Wozu das Ganze: mit 70 % kann NR3 nie mehr als ~10,5 dB wegnehmen,
    // auch dann nicht, wenn das Netz alles fuer Rauschen haelt.
    void unterVollemAnteilBleibtEtwasHoerbar()
    {
        auto daempfung = [](float anteil) {
            ExternalAudioNr nr;
            nr.setAmount(anteil);
            nr.setSlot(NrSlot::NR3);
            if (!nr.isActive()) { return -1.0; }
            std::mt19937 rng(20261130);
            std::uniform_real_distribution<float> d(-0.05f, 0.05f);
            std::vector<float> ein(48000 * 4 * 2);
            for (size_t i = 0; i < ein.size(); i += 2) { ein[i] = ein[i + 1] = d(rng); }
            auto aus = ein;
            for (size_t pos = 0; pos < aus.size(); pos += 960) {
                nr.process(aus.data() + pos, 480);
            }
            double e = 0.0, a = 0.0;
            for (size_t i = ein.size() - 48000 * 2; i < ein.size(); ++i) {
                e += double(ein[i]) * ein[i];
                a += double(aus[i]) * aus[i];
            }
            return 10.0 * std::log10(e / (a + 1e-20));
        };
        const double voll = daempfung(1.0f);
        if (voll < 0.0) { QSKIP("NR3 in diesem Bau nicht verfuegbar"); }
        const double teil = daempfung(0.7f);
        qInfo() << "Daempfung voll" << voll << "dB, bei 70 %" << teil << "dB";
        QVERIFY2(voll > 15.0, qPrintable(QString::number(voll)));
        QVERIFY2(teil > 5.0 && teil < 10.6, qPrintable(QString::number(teil)));
    }
};

QTEST_MAIN(TestFlexNr3Staerke)
#include "tst_flex_nr3_staerke.moc"
