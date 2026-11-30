// =================================================================
// tests/tst_tci_band.cpp  (Longpath)
// =================================================================
//
// Die Bandtaste aus der App: `band:<trx>,<band>;` (2026-11-30).
//
// Bisher schickte die App eine feste Bandmitte als `vfo:` und ging damit
// am Bandstapel vorbei: wer auf 40 m bei 7.185 LSB war und kurz auf 20 m
// ging, landete beim Zurueckgehen auf 7.100 statt dort, wo er war. Jetzt
// geht ein Druck in der App denselben Weg wie die Taste am Mac.
//
// Geprueft wird:
//   * ohne Anmeldung kein Wort;
//   * nur echte Amateurbaender sind eine Taste, mit oder ohne `m`;
//   * eine gesperrte Scheibe sagt es selbst (am Mac kaeme ein Hinweis,
//     den die App nie sieht);
//   * der Weg der Oberflaeche (setBandTaste) bekommt Scheibe und Band;
//   * ohne Oberflaeche und ohne Geraet nimmt der Server
//     RadioModel::onBandButtonClicked -- die Scheibe steht danach
//     WIRKLICH auf dem neuen Band;
//   * die Stapelmeldung geht an alle, ohne Komma im Feld.
//
// Gegenprobe gegen die alte Fassung: dort beantwortet niemand `band:`,
// jeder Pruefpunkt mit `warteAuf` laeuft in die Frist.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-30 - Neu, KI-gestuetzt mit Anthropic Claude Code,
//                 Betreiber Martin Fischer (OE5SOS).
// =================================================================

#ifdef HAVE_WEBSOCKETS

#include <QtTest>
#include <QSignalSpy>
#include <QWebSocket>

#include "core/TciServer.h"
#include "models/Band.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"
#include "models/bandstack/BandStackController.h"
#include "TciBurstHelfer.h"

using namespace Longpath;

namespace {
constexpr char kToken[] = "PRUEFTOKEN1234";
}  // namespace

class TestTciBand : public QObject {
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
                    for (const QString& z : m.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
                        if (z.startsWith(QStringLiteral("band_"))) {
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

    static QString alle(const Client& c) { return c.zeilen.join(QLatin1Char(' ')); }

private slots:
    void cleanup() { TciServer::setRemoteToken(QString()); }

    void ohneAnmeldungKeinWort()
    {
        RadioModel model;
        model.addSlice();
        TciServer server(&model);
        int gedrueckt = 0;
        server.setBandTaste([&](int, Band) { ++gedrueckt; });
        QVERIFY(starte(server));
        Client c;
        QVERIFY(verbinde(server, c, /*anmelden=*/false));

        c.ws.sendTextMessage(QStringLiteral("band:0,40;"));
        QTest::qWait(400);
        QVERIFY2(c.zeilen.isEmpty(), qPrintable(alle(c)));
        QCOMPARE(gedrueckt, 0);
    }

    void nurEchteBaender()
    {
        RadioModel model;
        model.addSlice();
        TciServer server(&model);
        int gedrueckt = 0;
        server.setBandTaste([&](int, Band) { ++gedrueckt; });
        QVERIFY(starte(server));
        Client c;
        QVERIFY2(verbinde(server, c), "Aufbau gescheitert");

        c.ws.sendTextMessage(QStringLiteral("band:0,99;"));
        QVERIFY2(warteAuf(c, QStringLiteral("band_err:0,unbekanntes band 99;")),
                 qPrintable(alle(c)));
        c.ws.sendTextMessage(QStringLiteral("band:0,GEN;"));
        QVERIFY2(warteAuf(c, QStringLiteral("band_err:0,unbekanntes band GEN;")),
                 qPrintable(alle(c)));
        c.ws.sendTextMessage(QStringLiteral("band:0,;"));
        QVERIFY2(warteAuf(c, QStringLiteral("band_err:0,unbekanntes band ;")),
                 qPrintable(alle(c)));
        c.ws.sendTextMessage(QStringLiteral("band:7,40;"));
        QVERIFY2(warteAuf(c, QStringLiteral("band_err:7,kein empfaenger;")),
                 qPrintable(alle(c)));
        QCOMPARE(gedrueckt, 0);
    }

    void dieTasteBekommtScheibeUndBand()
    {
        RadioModel model;
        model.addSlice();
        TciServer server(&model);
        QList<QPair<int, Band>> drucke;
        server.setBandTaste([&](int id, Band b) { drucke.append({id, b}); });
        QVERIFY(starte(server));
        Client c;
        QVERIFY2(verbinde(server, c), "Aufbau gescheitert");

        const int id = model.slices().at(0)->sliceIndex();
        c.ws.sendTextMessage(QStringLiteral("band:0,40m;"));
        QVERIFY2(warteAuf(c, QStringLiteral("band_ok:0,40m;")), qPrintable(alle(c)));
        c.ws.sendTextMessage(QStringLiteral("band:0,160;"));
        QVERIFY2(warteAuf(c, QStringLiteral("band_ok:0,160m;")), qPrintable(alle(c)));
        c.ws.sendTextMessage(QStringLiteral("band:0,6;"));
        QVERIFY2(warteAuf(c, QStringLiteral("band_ok:0,6m;")), qPrintable(alle(c)));

        QCOMPARE(drucke.size(), 3);
        QCOMPARE(drucke.at(0), qMakePair(id, Band::Band40m));
        QCOMPARE(drucke.at(1), qMakePair(id, Band::Band160m));
        QCOMPARE(drucke.at(2), qMakePair(id, Band::Band6m));
    }

    void gesperrtSagtEsSelbst()
    {
        RadioModel model;
        model.addSlice();
        model.slices().at(0)->setLocked(true);
        TciServer server(&model);
        int gedrueckt = 0;
        server.setBandTaste([&](int, Band) { ++gedrueckt; });
        QVERIFY(starte(server));
        Client c;
        QVERIFY2(verbinde(server, c), "Aufbau gescheitert");

        c.ws.sendTextMessage(QStringLiteral("band:0,20;"));
        QVERIFY2(warteAuf(c, QStringLiteral("band_err:0,gesperrt;")), qPrintable(alle(c)));
        QCOMPARE(gedrueckt, 0);
    }

    // Ohne Oberflaeche und ohne Geraet: der Weg ueber onBandButtonClicked.
    // Entscheidend ist nicht die Antwort, sondern dass die Scheibe danach
    // auf dem Band STEHT.
    void ohneOberflaecheStehtDieScheibeAufDemBand()
    {
        RadioModel model;
        model.addSlice();
        SliceModel* s = model.slices().at(0);
        QVERIFY(model.setActiveSliceById(s->sliceIndex()));
        s->setFrequency(14200000.0);
        QCOMPARE(bandFromFrequency(s->frequency()), Band::Band20m);

        TciServer server(&model);
        QVERIFY(starte(server));
        Client c;
        QVERIFY2(verbinde(server, c), "Aufbau gescheitert");

        c.ws.sendTextMessage(QStringLiteral("band:0,40;"));
        QVERIFY2(warteAuf(c, QStringLiteral("band_ok:0,40m;")), qPrintable(alle(c)));
        QCOMPARE(bandFromFrequency(s->frequency()), Band::Band40m);
    }

    void dieStapelmeldungGehtAnAlle()
    {
        RadioModel model;
        model.addSlice();
        QVERIFY(model.bandStack());
        TciServer server(&model);
        QVERIFY(starte(server));
        Client a, b;
        QVERIFY2(verbinde(server, a), "Aufbau a gescheitert");
        QVERIFY2(verbinde(server, b), "Aufbau b gescheitert");

        const int id = model.slices().at(0)->sliceIndex();
        emit model.bandStack()->recalled(id, QStringLiteral("40m: 7.185 LSB, 5 of 6"));
        const QString zeile = QStringLiteral("band_stapel:0,40m: 7.185 LSB · 5 of 6;");
        QVERIFY2(warteAuf(a, zeile), qPrintable(alle(a)));
        QVERIFY2(warteAuf(b, zeile), qPrintable(alle(b)));
    }

    // stop()/start() darf den Stapelhorcher nicht doppelt anhaengen.
    void nachNeustartNichtDoppelt()
    {
        RadioModel model;
        model.addSlice();
        TciServer server(&model);
        QVERIFY(starte(server));
        server.stop();
        QVERIFY(server.start(0));
        server.setTreatAllClientsAsRemoteForTest(true);
        Client c;
        QVERIFY2(verbinde(server, c), "Aufbau gescheitert");

        const int id = model.slices().at(0)->sliceIndex();
        emit model.bandStack()->recalled(id, QStringLiteral("20m: 14.250 USB, 1 of 1"));
        const QString zeile = QStringLiteral("band_stapel:0,20m: 14.250 USB · 1 of 1;");
        QVERIFY2(warteAuf(c, zeile), qPrintable(alle(c)));
        QTest::qWait(300);
        QCOMPARE(int(c.zeilen.count(zeile)), 1);
    }
};

QTEST_MAIN(TestTciBand)
#include "tst_tci_band.moc"

#else
#include <QtTest>
class TestTciBand : public QObject { Q_OBJECT };
QTEST_MAIN(TestTciBand)
#include "tst_tci_band.moc"
#endif
