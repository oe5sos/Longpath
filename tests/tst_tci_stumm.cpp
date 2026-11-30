// =================================================================
// tests/tst_tci_stumm.cpp  (Longpath)
// =================================================================
// no-port-check: Pruefstand, kein Port -- nennt Thetis console.cs nur, um
//   das nachgewiesene Verhalten (MUT = Audio.MuteRX1) zu begruenden.
//
// `mute:` aus der App schaltet den Lautsprecher der Station stumm
// (2026-11-30).
//
// Vorher setzte `mute:true;` nur einen Merker, den niemand las -- die App
// konnte den Mac nicht stummschalten. Thetis `MUT` (console.cs
// chkMUT_CheckedChanged [v2.10.3.15]) setzt Audio.MuteRX1, den
// Lautsprecher, nicht die Stroeme zu anderen Programmen. In Longpath ist
// das AudioEngine::setMasterMuted -- der Lautsprecherknopf der
// Hauptausgabe.
//
// Geprueft wird:
//   * `mute:true;` schaltet den Hauptausgang stumm, `mute:false;` wieder
//     laut, und die Meldung kommt GENAU einmal;
//   * schaltet der Mac (Lautsprecherknopf), hoeren alle Clients davon;
//   * `mute;` fragt den wirklichen Zustand ab;
//   * ohne Anmeldung aendert sich nichts;
//   * nach stop()/start() kommt eine Meldung nicht doppelt.
//
// Gegenprobe gegen die alte Fassung: dort bleibt der Hauptausgang laut,
// und vom Mac kommt keine Meldung.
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

#include "core/AudioEngine.h"
#include "core/TciServer.h"
#include "models/RadioModel.h"
#include "TciBurstHelfer.h"

using namespace Longpath;

namespace {
constexpr char kToken[] = "PRUEFTOKEN1234";
}  // namespace

class TestTciStumm : public QObject {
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
                        if (z.startsWith(QStringLiteral("mute:"))) {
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

    static int zaehle(const Client& c, const QString& zeile)
    {
        return int(c.zeilen.count(zeile));
    }

    // Die Init-Meldungen nach der Anmeldung tragen auch `mute:`. Fuer die
    // Pruefpunkte zaehlt nur, was DANACH kommt.
    static void vergiss(Client& c) { QTest::qWait(300); c.zeilen.clear(); }

private slots:
    void cleanup() { TciServer::setRemoteToken(QString()); }

    void ausDerAppStumm()
    {
        RadioModel model;
        AudioEngine* ton = model.audioEngine();
        QVERIFY(ton);
        QVERIFY(!ton->masterMuted());
        TciServer server(&model);
        QVERIFY(starte(server));
        Client c;
        QVERIFY2(verbinde(server, c), "Aufbau gescheitert");
        vergiss(c);

        c.ws.sendTextMessage(QStringLiteral("mute:true;"));
        QVERIFY2(warteAuf(c, QStringLiteral("mute:true;")), qPrintable(alle(c)));
        QVERIFY(ton->masterMuted());
        QTest::qWait(300);
        QCOMPARE(zaehle(c, QStringLiteral("mute:true;")), 1);

        c.ws.sendTextMessage(QStringLiteral("mute:false;"));
        QVERIFY2(warteAuf(c, QStringLiteral("mute:false;")), qPrintable(alle(c)));
        QVERIFY(!ton->masterMuted());
    }

    void derMacMeldetAnAlle()
    {
        RadioModel model;
        TciServer server(&model);
        QVERIFY(starte(server));
        Client a, b;
        QVERIFY2(verbinde(server, a), "Aufbau a gescheitert");
        QVERIFY2(verbinde(server, b), "Aufbau b gescheitert");
        vergiss(a); vergiss(b);

        // Der Lautsprecherknopf am Mac ruft genau das
        // (MasterOutputWidget, m_speakerBtn toggled).
        model.audioEngine()->setMasterMuted(true);
        QVERIFY2(warteAuf(a, QStringLiteral("mute:true;")), qPrintable(alle(a)));
        QVERIFY2(warteAuf(b, QStringLiteral("mute:true;")), qPrintable(alle(b)));

        a.ws.sendTextMessage(QStringLiteral("mute;"));
        QTest::qWait(300);
        QVERIFY2(zaehle(a, QStringLiteral("mute:true;")) >= 2, qPrintable(alle(a)));
        model.audioEngine()->setMasterMuted(false);
    }

    void ohneAnmeldungNichts()
    {
        RadioModel model;
        TciServer server(&model);
        QVERIFY(starte(server));
        Client c;
        QVERIFY(verbinde(server, c, /*anmelden=*/false));
        c.ws.sendTextMessage(QStringLiteral("mute:true;"));
        QTest::qWait(400);
        QVERIFY(!model.audioEngine()->masterMuted());
    }

    void nachNeustartNichtDoppelt()
    {
        RadioModel model;
        TciServer server(&model);
        QVERIFY(starte(server));
        server.stop();
        QVERIFY(server.start(0));
        server.setTreatAllClientsAsRemoteForTest(true);
        Client c;
        QVERIFY2(verbinde(server, c), "Aufbau gescheitert");
        vergiss(c);

        model.audioEngine()->setMasterMuted(true);
        QVERIFY2(warteAuf(c, QStringLiteral("mute:true;")), qPrintable(alle(c)));
        QTest::qWait(300);
        QCOMPARE(zaehle(c, QStringLiteral("mute:true;")), 1);
        model.audioEngine()->setMasterMuted(false);
    }
};

QTEST_MAIN(TestTciStumm)
#include "tst_tci_stumm.moc"

#else
#include <QtTest>
class TestTciStumm : public QObject { Q_OBJECT };
QTEST_MAIN(TestTciStumm)
#include "tst_tci_stumm.moc"
#endif
