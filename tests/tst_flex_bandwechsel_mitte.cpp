// no-port-check: Longpath-eigener Pruefstand.
// =================================================================
// tests/tst_flex_bandwechsel_mitte.cpp  (Longpath)
// =================================================================
//
// Nach einem Bandwechsel an der Flex steht die VFO-Marke in der Mitte
// des Panadapters -- nicht am Rand.
//
// Betreiber am 2026-12-01 an der FLEX-8400: 20 m -> 80 m ueber die
// Band-Pille, VFO 3,678.100 LSB, der Panadapter zeigte 3,674–3,714 MHz
// („PANADAPTER · 3.694047 MHZ"), die Marke klebte am linken Rand. Im
// Protokoll (longpath-20261201-124335.log):
//
//     02.249  Scheibe laeuft aus dem Bild — Panadapter nachgezogen
//     02.295  Fenster 3.69405 ragt ueber die Daten 14.0512–14.091
//     02.612  Ausschnitt selbst nachgefuehrt 3.65817–3.69803  (richtig)
//     02.644  Ausschnitt selbst nachgefuehrt 3.67411–3.71398  (gewinnt)
//
// RadioModel zentrierte den Panadapter auf die Scheibe; das Fenster war
// dem VFO an den Rand nachgescrollt, und die Ausrichtung schickte diese
// Randstellung hinterher, bevor die Maschine den ersten Zug quittiert
// hatte. Die spaetere Quittung gewann.
//
// Nachgestellt: das echte Hauptfenster an einer falschen Maschine auf
// 127.0.0.1, die `display pan set` wie die echte erst nach rund 350 ms
// quittiert; die Bildrahmen kommen laufend. Bandwechsel ueber den
// 80m-Knopf der Leiste. Geprueft wird, wohin der Panadapter der
// Maschine zuletzt gezogen wurde, und wo die Fenstermitte steht.
//
// Gegenprobe: ohne die Behebung (FlexFensterZug::fensterRagtHinaus,
// RadioModel::flexPanZugUnterwegs) zieht der letzte Befehl auf die
// Randstellung, und die Mitte steht 16 kHz neben dem VFO.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-01 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest/QtTest>

#include <QHostAddress>
#include <QPushButton>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <cmath>

#include "core/AppSettings.h"
#include "gui/MainWindow.h"
#include "gui/SpectrumWidget.h"
#include "gui/widgets/CommandBar.h"
#include "models/Band.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

using namespace Longpath;

namespace {

const QString kPan = QStringLiteral("0x40000000");
constexpr double kBreiteHz = 39'867.0;     // wie am Geraet
constexpr int    kQuittungMs = 350;        // gemessen: 363 ms

// Eine falsche Maschine wie in tst_flex_zoomzug -- nur quittiert sie
// den Zug am Panadapter so spaet wie die echte. Ein sofortiges „R|0|"
// schliesst das Zeitfenster, in dem die Ausrichtung dazwischenfuhr.
class FalscheMaschine : public QObject
{
    Q_OBJECT
public:
    explicit FalscheMaschine(QObject* parent = nullptr) : QObject(parent)
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            m_client = m_server.nextPendingConnection();
            connect(m_client, &QTcpSocket::readyRead, this, &FalscheMaschine::lesen);
            schreiben(QStringLiteral("V1.4.0.0"));
            schreiben(QStringLiteral("H5081495E"));
        });
    }

    bool hoeren() { return m_server.listen(QHostAddress::LocalHost, 0); }
    quint16 port() const { return m_server.serverPort(); }

    QMap<QString, QString> antworten;
    QMap<QString, QStringList> nachschub;
    QStringList empfangeneBefehle;

    void schreiben(const QString& zeile)
    {
        if (m_client) {
            m_client->write((zeile + QLatin1Char('\n')).toUtf8());
            m_client->flush();
        }
    }

    /// Die Mitten aller `display pan set … center=…`, in Reihenfolge.
    QList<double> panMitten() const
    {
        QList<double> out;
        const QRegularExpression re(QStringLiteral("center=([0-9.]+)"));
        for (const QString& b : empfangeneBefehle) {
            if (!b.startsWith(QLatin1String("display pan set"))) { continue; }
            const auto m = re.match(b);
            if (m.hasMatch()) { out << m.captured(1).toDouble() * 1.0e6; }
        }
        return out;
    }

private slots:
    void lesen()
    {
        m_puffer.append(m_client->readAll());
        int nl;
        while ((nl = m_puffer.indexOf('\n')) >= 0) {
            const QString zeile = QString::fromUtf8(m_puffer.left(nl)).trimmed();
            m_puffer.remove(0, nl + 1);
            if (zeile.isEmpty() || !zeile.startsWith(QLatin1Char('C'))) { continue; }
            const int pipe = zeile.indexOf(QLatin1Char('|'));
            if (pipe < 0) { continue; }
            const quint32 seq = zeile.mid(1, pipe - 1).toUInt();
            const QString befehl = zeile.mid(pipe + 1);
            empfangeneBefehle << befehl;

            QString antwort = QStringLiteral("0|");
            QString treffer;
            for (auto it = antworten.cbegin(); it != antworten.cend(); ++it) {
                if (befehl.startsWith(it.key())) {
                    antwort = it.value();
                    treffer = it.key();
                    break;
                }
            }
            const QString r = QStringLiteral("R%1|%2").arg(seq).arg(antwort);
            const QStringList extra = nachschub.value(treffer);
            const auto senden = [this, r, extra] {
                schreiben(r);
                for (const QString& e : extra) { schreiben(e); }
            };
            if (befehl.startsWith(QLatin1String("display pan set"))) {
                QTimer::singleShot(kQuittungMs, this, senden);
            } else {
                senden();
            }
        }
    }

private:
    QTcpServer  m_server;
    QTcpSocket* m_client{nullptr};
    QByteArray  m_puffer;
};

void richteAnmeldungEin(FalscheMaschine& radio)
{
    radio.antworten.insert(QStringLiteral("client program"),
                           QStringLiteral("10000002|unknown client program Longpath"));
    radio.antworten.insert(QStringLiteral("client gui"),
                           QStringLiteral("0|11112222-3333-4444-5555-666677778888"));
    radio.antworten.insert(QStringLiteral("slice list"), QStringLiteral("0|"));
    radio.antworten.insert(QStringLiteral("display panafall create"),
                           QStringLiteral("0|0x40000000,0x42000000"));
    radio.antworten.insert(QStringLiteral("slice create"), QStringLiteral("0|0"));
    radio.nachschub.insert(QStringLiteral("slice create"),
        {QStringLiteral("S5081495E|slice 0 in_use=1 RF_frequency=14.087000 mode=USB audio_level=50")});
}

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

QPushButton* knopf(MainWindow& mw, const QString& text)
{
    CommandBar* leiste = mw.commandBarForTest();
    if (!leiste) { return nullptr; }
    for (QPushButton* b : leiste->findChildren<QPushButton*>()) {
        if (b->text() == text) { return b; }
    }
    return nullptr;
}

} // namespace

class TstFlexBandwechselMitte : public QObject
{
    Q_OBJECT

private slots:

    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    void init() { AppSettings::instance().clear(); }

    void nachDemBandwechselStehtDerVfoInDerMitte()
    {
        MainWindow mw;
        RadioModel* rm = mw.radioModelForTest();
        QVERIFY(rm);

        // 80 m war schon einmal dran: 3,678.100 LSB. Hinterlegt, bevor
        // die Maschine da ist -- sonst ginge jedes Hin und Her als
        // `slice tune` hinaus.
        {
            SliceModel* s0 = rm->activeSlice();
            if (!s0) {
                rm->setActiveSlice(rm->addSlice());
                s0 = rm->activeSlice();
            }
            QVERIFY(s0);
            const double f = s0->frequency();
            const DSPMode m = s0->dspMode();
            s0->setFrequency(3'678'100.0);
            s0->setDspMode(DSPMode::LSB);
            s0->saveToSettings(Band::Band80m);
            s0->setFrequency(f);
            s0->setDspMode(m);
        }

        FalscheMaschine radio;
        QVERIFY(radio.hoeren());
        richteAnmeldungEin(radio);

        QSignalSpy frequenz(rm, &RadioModel::flexSliceFrequencyChanged);
        rm->connectToRadio(flexInfo(radio.port()));
        QVERIFY(rm->flexConnection() != nullptr);
        QVERIFY(frequenz.wait(8000));
        QTRY_VERIFY(rm->flexConnection()->isConnected());

        // Die Maschine meldet ihren Panadapter: 39,867 kHz um 14,087.
        radio.schreiben(QStringLiteral(
            "S5081495E|display pan %1 center=14.087000 bandwidth=%2 "
            "y_pixels=700").arg(kPan).arg(kBreiteHz / 1.0e6, 0, 'f', 6));

        SpectrumWidget* sw = rm->spectrumWidget();
        QVERIFY2(sw, "kein Panadapter-Fenster");
        // CTUN aus, wie an Martins Station: nur dann scrollt das Fenster
        // dem VFO an den Rand nach (SpectrumWidget::setVfoFrequency,
        // core/FensterRandScroll.h) -- und genau diese Randstellung
        // schickte die Ausrichtung hinaus.
        sw->setCtunEnabled(false);
        SliceModel* s = rm->activeSlice();
        QVERIFY2(s, "keine aktive Scheibe");
        QTRY_COMPARE(qint64(s->frequency()), qint64(14'087'000));
        QTRY_VERIFY(std::abs(sw->centerFrequency() - 14'087'000.0) < 100.0);


        // Die Bildrahmen der Maschine, laufend wie am Geraet (25/s).
        QTimer rahmen;
        rahmen.setInterval(40);
        connect(&rahmen, &QTimer::timeout, rm, [rm] {
            emit rm->flexSpectrumReady(0x40000000u, QVector<float>(1024, -110.0f));
        });
        rahmen.start();

        // Die Ruhe nach dem Verbinden abwarten (FlexFensterZug::
        // kRuheNachVerbindenMs), sonst richtet ohnehin niemand aus.
        QTest::qWait(4500);
        radio.empfangeneBefehle.clear();

        QVERIFY2(s->hasSettingsFor(Band::Band80m), "80 m ist nicht hinterlegt");
        QPushButton* b80 = knopf(mw, QStringLiteral("80m"));
        QVERIFY2(b80, "kein 80m-Knopf in der Leiste");
        b80->click();
        QCOMPARE(qint64(s->frequency()), qint64(3'678'100));

        // Alle Zuege quittiert, und eine Ausrichtung haette ihre zwei
        // Sekunden Abstand gehabt.
        QTest::qWait(3000);
        rahmen.stop();

        const QList<double> mitten = radio.panMitten();
        QVERIFY2(!mitten.isEmpty(), "kein Zug am Panadapter nach dem Bandwechsel");
        QVERIFY2(std::abs(mitten.last() - 3'678'100.0) < 100.0,
                 qPrintable(QStringLiteral("Panadapter zuletzt auf %1 Hz gezogen "
                                           "(alle: %2) -- erwartet 3678100")
                                .arg(mitten.last(), 0, 'f', 0)
                                .arg([&] {
                                    QStringList t;
                                    for (double m : mitten) { t << QString::number(m, 'f', 0); }
                                    return t.join(QStringLiteral(", "));
                                }())));
        QVERIFY2(std::abs(sw->centerFrequency() - 3'678'100.0) < kBreiteHz * 0.05,
                 qPrintable(QStringLiteral("Fenstermitte %1 Hz, VFO 3678100 -- "
                                           "die Marke steht nicht in der Mitte")
                                .arg(sw->centerFrequency(), 0, 'f', 0)));

        rm->disconnectFromRadio();
    }
};

QTEST_MAIN(TstFlexBandwechselMitte)
#include "tst_flex_bandwechsel_mitte.moc"
