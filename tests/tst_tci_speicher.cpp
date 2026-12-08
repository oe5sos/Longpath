// =================================================================
// tests/tst_tci_speicher.cpp  (Longpath)
// =================================================================
//
// Speicherkanaele fuer die App ueber TCI (2026-11-30):
//   memory_list:;            -> memory_zeile:<nr>,<hz>,<mode>,<name>; ... memory_list_ok:<n>;
//   memory_recall:<trx>,<nr>; -> memory_recall_ok:<nr>; / memory_err:<grund>;
//
// Dieselben Zeilen wie die Flex-Bruecke, damit die App beide gleich liest.
// Geprueft wird:
//   * die Liste kommt aus RadioModel::memories(), Frequenz in Hz, Name;
//   * ein Abruf stellt die AKTIVE Scheibe wirklich um (RadioModel::recallMemory);
//   * ein unbekannter Platz und eine gesperrte Scheibe werden abgelehnt;
//   * ohne Anmeldung kein Wort.
//
// Gegenprobe gegen die alte Fassung: dort beantwortet niemand memory_*.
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
#include "models/MemoryList.h"
#include "models/MemoryRecord.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"
#include "TciBurstHelfer.h"

using namespace Longpath;

namespace {
constexpr char kToken[] = "PRUEFTOKEN1234";

MemoryRecord platz(double mhz, DSPMode mode, const QString& name)
{
    MemoryRecord r;
    r.rxFreqMHz = mhz;
    r.dspMode = mode;
    r.name = name;
    r.rxFilterLow = mode == DSPMode::LSB ? -2800 : 100;
    r.rxFilterHigh = mode == DSPMode::LSB ? -100 : 2800;
    return r;
}
}  // namespace

class TestTciSpeicher : public QObject {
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
                        if (z.startsWith(QStringLiteral("memory_"))) {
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

    void listeUndAbruf()
    {
        RadioModel model;
        model.addSlice();
        SliceModel* s = model.slices().at(0);
        QVERIFY(model.setActiveSliceById(s->sliceIndex()));
        s->setFrequency(14200000.0);
        QVERIFY(model.memories());
        model.memories()->add(platz(7.155, DSPMode::LSB, QStringLiteral("OE Runde")));
        model.memories()->add(platz(14.074, DSPMode::USB, QStringLiteral("FT8, abends")));

        TciServer server(&model);
        QVERIFY(starte(server));
        Client c;
        QVERIFY2(verbinde(server, c), "Aufbau gescheitert");

        c.ws.sendTextMessage(QStringLiteral("memory_list:;"));
        QVERIFY2(warteAuf(c, QStringLiteral("memory_list_ok:2;")), qPrintable(alle(c)));
        QVERIFY2(c.zeilen.contains(QStringLiteral("memory_zeile:0,7155000,lsb,OE Runde;")),
                 qPrintable(alle(c)));
        // Das Komma im Namen ist bei TCI ein Feldtrenner und faellt heraus.
        QVERIFY2(c.zeilen.contains(QStringLiteral("memory_zeile:1,14074000,usb,FT8 abends;")),
                 qPrintable(alle(c)));

        c.ws.sendTextMessage(QStringLiteral("memory_recall:0,0;"));
        QVERIFY2(warteAuf(c, QStringLiteral("memory_recall_ok:0;")), qPrintable(alle(c)));
        QCOMPARE(qRound64(s->frequency()), qint64(7155000));
        QCOMPARE(s->dspMode(), DSPMode::LSB);

        c.ws.sendTextMessage(QStringLiteral("memory_recall:0,5;"));
        QVERIFY2(warteAuf(c, QStringLiteral("memory_err:kein speicher 5;")), qPrintable(alle(c)));
    }

    /// Add/Copy/Delete wie die Knoepfe im Memories-Fenster (2026-12-08).
    void anlegenKopierenLoeschen()
    {
        RadioModel model;
        model.addSlice();
        SliceModel* s = model.slices().at(0);
        QVERIFY(model.setActiveSliceById(s->sliceIndex()));
        s->setFrequency(10136000.0);
        model.memories()->clear();
        model.memories()->add(platz(7.155, DSPMode::LSB, QStringLiteral("OE Runde")));

        TciServer server(&model);
        QVERIFY(starte(server));
        Client c;
        QVERIFY2(verbinde(server, c), "Aufbau gescheitert");

        c.ws.sendTextMessage(QStringLiteral("memory_add:;"));
        QVERIFY2(warteAuf(c, QStringLiteral("memory_add_ok:1;")), qPrintable(alle(c)));
        QCOMPARE(model.memories()->count(), 2);
        QCOMPARE(qRound64(model.memories()->at(1).rxFreqMHz * 1e6), qint64(10136000));

        c.ws.sendTextMessage(QStringLiteral("memory_copy:0;"));
        QVERIFY2(warteAuf(c, QStringLiteral("memory_copy_ok:2;")), qPrintable(alle(c)));
        QCOMPARE(model.memories()->at(2).name, QStringLiteral("OE Runde"));

        c.ws.sendTextMessage(QStringLiteral("memory_delete:0;"));
        QVERIFY2(warteAuf(c, QStringLiteral("memory_delete_ok:0;")), qPrintable(alle(c)));
        QCOMPARE(model.memories()->count(), 2);
        QCOMPARE(qRound64(model.memories()->at(0).rxFreqMHz * 1e6), qint64(10136000));

        c.ws.sendTextMessage(QStringLiteral("memory_delete:9;"));
        QVERIFY2(warteAuf(c, QStringLiteral("memory_err:kein speicher 9;")), qPrintable(alle(c)));
        QCOMPARE(model.memories()->count(), 2);
    }

    void gesperrtBleibtStehen()
    {
        RadioModel model;
        model.addSlice();
        SliceModel* s = model.slices().at(0);
        QVERIFY(model.setActiveSliceById(s->sliceIndex()));
        s->setFrequency(14200000.0);
        model.memories()->add(platz(7.155, DSPMode::LSB, QStringLiteral("OE Runde")));
        s->setLocked(true);

        TciServer server(&model);
        QVERIFY(starte(server));
        Client c;
        QVERIFY2(verbinde(server, c), "Aufbau gescheitert");
        c.ws.sendTextMessage(QStringLiteral("memory_recall:0,0;"));
        QVERIFY2(warteAuf(c, QStringLiteral("memory_err:gesperrt;")), qPrintable(alle(c)));
        QCOMPARE(qRound64(s->frequency()), qint64(14200000));
    }

    void ohneAnmeldungKeinWort()
    {
        RadioModel model;
        model.addSlice();
        model.memories()->add(platz(7.155, DSPMode::LSB, QStringLiteral("OE Runde")));
        TciServer server(&model);
        QVERIFY(starte(server));
        Client c;
        QVERIFY(verbinde(server, c, /*anmelden=*/false));
        c.ws.sendTextMessage(QStringLiteral("memory_list:;"));
        QTest::qWait(400);
        QVERIFY2(c.zeilen.isEmpty(), qPrintable(alle(c)));
    }
};

QTEST_MAIN(TestTciSpeicher)
#include "tst_tci_speicher.moc"

#else
#include <QtTest>
class TestTciSpeicher : public QObject { Q_OBJECT };
QTEST_MAIN(TestTciSpeicher)
#include "tst_tci_speicher.moc"
#endif
