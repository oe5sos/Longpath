// Prüfstand: die Antenne aus der App wechseln (2026-11-29).
//
//     antenna:<trx>;            -> antenna_ist:<trx>,<rx>,<tx>;
//     antenna_list:;            -> antenna_list:<rx1|rx2|..>,<tx1|tx2|..>;
//     antenna_rx:<trx>,<name>;  -> antenna_ok:rx,<trx>,<name>;
//     antenna_tx:<trx>,<name>;  -> antenna_ok:tx,<trx>,<name>;
//                               oder antenna_err:<trx>,<grund>;
//
// Die Zusagen, die hier festgehalten sind:
//
//   * Angeboten und angenommen wird nur, was das GERÄT hat. An der Flex
//     ist das die Liste, die sie selbst meldet (`ant_list=` /
//     `tx_ant_list=`) — dort gibt es kein ANT3. Ein Name, den es nicht
//     gibt, ist ein Nein mit Grund, kein stilles Ja.
//   * Geschrieben wird in die Scheibe (dieselbe Stelle wie die Kopfleiste),
//     nicht an ihr vorbei.
//   * Die SENDEantenne schaltet während des Sendens NICHT um, und die
//     Antwort sagt warum. Die Empfangsantenne darf.
//   * Jede Änderung — gleich woher — hören alle Clients.
//   * Ohne Anmeldung keine Auskunft und kein Schalten.
//   * Die Liste eines OpenHPSDR-Geräts ist dieselbe wie im Aufklappfeld
//     des Panadapters (ohne den Umgehungsschalter „RX out on TX").

#ifdef HAVE_WEBSOCKETS

#include <QtTest>
#include <QSignalSpy>
#include <QWebSocket>

#include "core/AntennaLabels.h"
#include "core/BoardCapabilities.h"
#include "core/SkuUiProfile.h"
#include "core/TciServer.h"
#include "gui/AntennaPopupBuilder.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"
#include "TciBurstHelfer.h"

using namespace Longpath;

namespace {
constexpr char kToken[] = "PRUEFTOKEN1234";

/// Ein Scheibenschub, wie ihn die Flex 8400 nach `sub slice all` schickt
/// (Auszug; die Listen sind die des Geräts an der Station).
QMap<QString, QString> flexScheibenschub()
{
    return {
        {QStringLiteral("ant_list"),    QStringLiteral("ANT1,ANT2,RX_A,RX_B,XVTA,XVTB")},
        {QStringLiteral("tx_ant_list"), QStringLiteral("ANT1,ANT2,XVTA,XVTB")},
        {QStringLiteral("rxant"),       QStringLiteral("ANT1")},
        {QStringLiteral("txant"),       QStringLiteral("ANT1")},
    };
}
}  // namespace

class TestTciAntenne : public QObject {
    Q_OBJECT

private:
    struct Client {
        QWebSocket ws;
        QStringList zeilen;
    };

    bool verbinde(TciServer& server, Client& c, bool anmelden = true)
    {
        connect(&c.ws, &QWebSocket::textMessageReceived, this,
                [&c](const QString& m) {
                    // Ein Rahmen kann mehrere Zeilen tragen.
                    for (const QString& z : m.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
                        if (z.startsWith(QStringLiteral("antenna"))) {
                            c.zeilen << z + QLatin1Char(';');
                        }
                    }
                });
        QSignalSpy verbunden(&c.ws, &QWebSocket::connected);
        c.ws.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port())));
        if (!verbunden.wait(2000)) { return false; }
        if (!anmelden) { return true; }
        c.ws.sendTextMessage(QStringLiteral("auth:%1;").arg(QLatin1String(kToken)));
        return TciTest::warteAufReady(c.ws);
    }

    bool starte(TciServer& server)
    {
        if (!TciServer::setRemoteToken(QString::fromLatin1(kToken))) { return false; }
        if (!server.start(0)) { return false; }
        server.setTreatAllClientsAsRemoteForTest(true);
        return true;
    }

    static bool warteAuf(Client& c, const QString& zeile, int grenzeMs = 4000)
    {
        QElapsedTimer uhr; uhr.start();
        while (uhr.elapsed() < grenzeMs) {
            if (c.zeilen.contains(zeile)) { return true; }
            QTest::qWait(25);
        }
        return false;
    }

    static bool warteAufAnfang(Client& c, const QString& anfang, int grenzeMs = 4000)
    {
        QElapsedTimer uhr; uhr.start();
        while (uhr.elapsed() < grenzeMs) {
            for (const QString& z : c.zeilen) {
                if (z.startsWith(anfang)) { return true; }
            }
            QTest::qWait(25);
        }
        return false;
    }

    static QString alle(const Client& c) { return c.zeilen.join(QLatin1Char(' ')); }

private slots:
    void cleanup() { TciServer::setRemoteToken(QString()); }

    // ── Ohne Alex keine Umschaltung — und das ist eine Auskunft ────────
    void ohneUmschaltungIstDieListeLeer()
    {
        RadioModel model;
        model.addSlice();
        TciServer server(&model);
        QVERIFY(starte(server));
        Client c;
        QVERIFY2(verbinde(server, c), "Aufbau gescheitert");

        c.ws.sendTextMessage(QStringLiteral("antenna_list:;"));
        QVERIFY2(warteAuf(c, QStringLiteral("antenna_list:,;")), qPrintable(alle(c)));

        const QString vorher = model.slices().at(0)->rxAntenna();
        c.ws.sendTextMessage(QStringLiteral("antenna_rx:0,ANT2;"));
        QVERIFY2(warteAuf(c, QStringLiteral("antenna_err:0,keine umschaltung;")),
                 qPrintable(alle(c)));
        QCOMPARE(model.slices().at(0)->rxAntenna(), vorher);
    }

    // ── start;/stop; im Init-Burst folgt dem Verbindungszustand ─────────
    // An der Flex gibt es kein m_connection: isConnected() ist falsch, der
    // Zustand trotzdem Connected. Bis 2026-12-15 kam dort immer `stop;`.
    void startBeimAnmeldenAuchOhneOpenHpsdrVerbindung()
    {
        for (const bool verbunden : {true, false}) {
            RadioModel model;
            model.addSlice();
            if (verbunden) { model.setConnectionStateForTest(ConnectionState::Connected); }
            QVERIFY(!model.isConnected());
            TciServer server(&model);
            QVERIFY(starte(server));
            Client c;
            QStringList burst;
            connect(&c.ws, &QWebSocket::textMessageReceived, this,
                    [&burst](const QString& m) { burst << m.split(QLatin1Char(';'), Qt::SkipEmptyParts); });
            QVERIFY2(verbinde(server, c), "Aufbau gescheitert");
            QCOMPARE(burst.contains(QStringLiteral("start")), verbunden);
            QCOMPARE(burst.contains(QStringLiteral("stop")), !verbunden);
        }
    }

    // ── Die Flex nennt ihre Antennen selbst ─────────────────────────────
    void flexListeUndUmschalten()
    {
        RadioModel model;
        model.addSlice();
        model.setzeFlexSliceIdForTest(QStringLiteral("0"));
        TciServer server(&model);
        QVERIFY(starte(server));
        Client c;
        QVERIFY2(verbinde(server, c), "Aufbau gescheitert");

        model.flexApdStatusForTest(QStringLiteral("slice 0"), flexScheibenschub());
        c.ws.sendTextMessage(QStringLiteral("antenna_list:;"));
        QVERIFY2(warteAuf(c, QStringLiteral(
                     "antenna_list:ANT1|ANT2|RX_A|RX_B|XVTA|XVTB,ANT1|ANT2|XVTA|XVTB;")),
                 qPrintable(alle(c)));

        SliceModel* s = model.slices().at(0);
        // Klein geschrieben, wie man es tippt; gestellt wird der Name des Geräts.
        c.ws.sendTextMessage(QStringLiteral("antenna_rx:0,rx_a;"));
        QVERIFY2(warteAuf(c, QStringLiteral("antenna_ok:rx,0,RX_A;")), qPrintable(alle(c)));
        QCOMPARE(s->rxAntenna(), QStringLiteral("RX_A"));

        c.ws.sendTextMessage(QStringLiteral("antenna_tx:0,ANT2;"));
        QVERIFY2(warteAuf(c, QStringLiteral("antenna_ok:tx,0,ANT2;")), qPrintable(alle(c)));
        QCOMPARE(s->txAntenna(), QStringLiteral("ANT2"));

        c.ws.sendTextMessage(QStringLiteral("antenna:0;"));
        QVERIFY2(warteAuf(c, QStringLiteral("antenna_ist:0,RX_A,ANT2;")), qPrintable(alle(c)));

        // ANT3 hat die Flex nicht; RX_A ist keine Sendeantenne.
        c.ws.sendTextMessage(QStringLiteral("antenna_rx:0,ANT3;"));
        QVERIFY2(warteAuf(c, QStringLiteral("antenna_err:0,unbekannte antenne ANT3;")),
                 qPrintable(alle(c)));
        c.ws.sendTextMessage(QStringLiteral("antenna_tx:0,RX_A;"));
        QVERIFY2(warteAuf(c, QStringLiteral("antenna_err:0,unbekannte antenne RX_A;")),
                 qPrintable(alle(c)));
        QCOMPARE(s->rxAntenna(), QStringLiteral("RX_A"));
        QCOMPARE(s->txAntenna(), QStringLiteral("ANT2"));

        // Einen Empfänger, den es nicht gibt, nicht still auf 0 legen.
        c.ws.sendTextMessage(QStringLiteral("antenna_rx:1,ANT1;"));
        QVERIFY2(warteAuf(c, QStringLiteral("antenna_err:1,kein empfaenger;")),
                 qPrintable(alle(c)));
        QCOMPARE(s->rxAntenna(), QStringLiteral("RX_A"));
    }

    // ── Beim Senden schaltet die Sendeantenne nicht ─────────────────────
    void sendeantenneNichtWaehrendDesSendens()
    {
        RadioModel model;
        model.addSlice();
        model.setzeFlexSliceIdForTest(QStringLiteral("0"));
        model.flexApdStatusForTest(QStringLiteral("slice 0"), flexScheibenschub());
        TciServer server(&model);
        QVERIFY(starte(server));
        Client c;
        QVERIFY2(verbinde(server, c), "Aufbau gescheitert");
        SliceModel* s = model.slices().at(0);
        s->setTxAntenna(QStringLiteral("ANT1"));

        model.radioStatus().setTransmitting(true);
        c.ws.sendTextMessage(QStringLiteral("antenna_tx:0,ANT2;"));
        QVERIFY2(warteAuf(c, QStringLiteral("antenna_err:0,senden laeuft;")),
                 qPrintable(alle(c)));
        QCOMPARE(s->txAntenna(), QStringLiteral("ANT1"));

        // Die Empfangsantenne darf trotzdem wechseln.
        c.ws.sendTextMessage(QStringLiteral("antenna_rx:0,RX_B;"));
        QVERIFY2(warteAuf(c, QStringLiteral("antenna_ok:rx,0,RX_B;")), qPrintable(alle(c)));
        QCOMPARE(s->rxAntenna(), QStringLiteral("RX_B"));

        model.radioStatus().setTransmitting(false);
        c.ws.sendTextMessage(QStringLiteral("antenna_tx:0,ANT2;"));
        QVERIFY2(warteAuf(c, QStringLiteral("antenna_ok:tx,0,ANT2;")), qPrintable(alle(c)));
        QCOMPARE(s->txAntenna(), QStringLiteral("ANT2"));
    }

    // ── Jede Änderung hören alle ────────────────────────────────────────
    void aenderungenGehenAnAlle()
    {
        RadioModel model;
        model.addSlice();
        model.setzeFlexSliceIdForTest(QStringLiteral("0"));
        TciServer server(&model);
        QVERIFY(starte(server));
        Client a, b;
        QVERIFY2(verbinde(server, a), "Aufbau A gescheitert");
        QVERIFY2(verbinde(server, b), "Aufbau B gescheitert");

        // Die Flex meldet ihre Liste erst nach dem Anmelden.
        model.flexApdStatusForTest(QStringLiteral("slice 0"), flexScheibenschub());
        QVERIFY2(warteAufAnfang(b, QStringLiteral("antenna_list:ANT1|ANT2|RX_A")),
                 qPrintable(alle(b)));

        // Umschalten am Mac (Kopfleiste) — beide hören es.
        model.slices().at(0)->setRxAntenna(QStringLiteral("ANT2"));
        QVERIFY2(warteAufAnfang(a, QStringLiteral("antenna_ist:0,ANT2,")), qPrintable(alle(a)));
        QVERIFY2(warteAufAnfang(b, QStringLiteral("antenna_ist:0,ANT2,")), qPrintable(alle(b)));

        // Umschalten aus Client A — B hört es.
        a.ws.sendTextMessage(QStringLiteral("antenna_tx:0,XVTA;"));
        QVERIFY2(warteAuf(b, QStringLiteral("antenna_ist:0,ANT2,XVTA;")), qPrintable(alle(b)));
    }

    // ── Ohne Anmeldung nichts ───────────────────────────────────────────
    void ohneAnmeldungKeineAntwortUndKeinSchalten()
    {
        RadioModel model;
        model.addSlice();
        model.setzeFlexSliceIdForTest(QStringLiteral("0"));
        model.flexApdStatusForTest(QStringLiteral("slice 0"), flexScheibenschub());
        TciServer server(&model);
        QVERIFY(starte(server));
        Client c;
        QVERIFY2(verbinde(server, c, /*anmelden=*/false), "Aufbau gescheitert");
        SliceModel* s = model.slices().at(0);
        s->setRxAntenna(QStringLiteral("ANT1"));
        c.zeilen.clear();

        c.ws.sendTextMessage(QStringLiteral("antenna_rx:0,ANT2;"));
        c.ws.sendTextMessage(QStringLiteral("antenna_list:;"));
        QTest::qWait(600);
        QCOMPARE(s->rxAntenna(), QStringLiteral("ANT1"));
        for (const QString& z : c.zeilen) {
            QVERIFY2(!z.startsWith(QStringLiteral("antenna_ok"))
                         && !z.startsWith(QStringLiteral("antenna_list")),
                     qPrintable(z));
        }
    }

    // ── OpenHPSDR: dieselbe Liste wie im Panadapter ─────────────────────
    void hpsdrListeWieImPanadapter()
    {
        for (const HPSDRModel m : {HPSDRModel::ANAN10E, HPSDRModel::ANAN100D,
                                   HPSDRModel::ORIONMKII, HPSDRModel::ANAN8000D}) {
            const SkuUiProfile sku = skuUiProfileFor(m);
            const BoardCapabilities& caps =
                BoardCapsTable::forBoard(boardForModel(m));
            for (const bool rx : {true, false}) {
                QStringList panel = AntennaPopupBuilder::labels(
                    caps, sku, rx ? AntennaPopupBuilder::Mode::RX
                                  : AntennaPopupBuilder::Mode::TX);
                panel.removeAll(QStringLiteral("RX out on TX"));
                QCOMPARE(antennaLabelsFor(caps, sku, rx), panel);
            }
        }
    }
};

QTEST_MAIN(TestTciAntenne)
#include "tst_tci_antenne.moc"

#else
#include <QtTest>
class TestTciAntenne : public QObject { Q_OBJECT };
QTEST_MAIN(TestTciAntenne)
#include "tst_tci_antenne.moc"
#endif
