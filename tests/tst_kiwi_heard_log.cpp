// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath-eigen. Verzeichnis "hat mich gehoert" (KiwiHeardLog) und seine
// Anzeige im Fenster "Wo werde ich gehoert".
//
// Betreiber 2026-12-06: "vielleicht solle man die kiwis auch vermerken, wo
// man empfangen worden ist!"

#include <QtTest>
#include <QPushButton>
#include <QTemporaryDir>

#include "core/KiwiHeardLog.h"
#include "gui/KiwiHearingDialog.h"

using namespace Longpath;

namespace {
KiwiHearMeMeter::Result hears(int s, double snr = 20.0)
{
    KiwiHearMeMeter::Result r;
    r.verdict = KiwiHearMeMeter::Verdict::Hears;
    r.sUnits = s;
    r.snrDb = snr;
    return r;
}

KiwiHeardEntry feuerkogel()
{
    KiwiHeardEntry e;
    e.endpoint = QStringLiteral("feuerkogel.example:8073");
    e.name = QStringLiteral("Feuerkogel");
    e.km = 12.0;
    e.hasPosition = true;
    e.lat = 47.81;
    e.lon = 13.72;
    return e;
}
}

class TstKiwiHeardLog : public QObject {
    Q_OBJECT
private slots:
    void nurHoertMichWirdVermerkt()
    {
        KiwiHeardLog log;
        const QDateTime t = QDateTime(QDate(2026, 12, 6), QTime(9, 51), QTimeZone::UTC);
        KiwiHearMeMeter::Result nichts;
        nichts.verdict = KiwiHearMeMeter::Verdict::Nothing;
        QVERIFY(!log.note(feuerkogel(), nichts, 7.1e6, t, 1));
        KiwiHearMeMeter::Result warte;
        QVERIFY(!log.note(feuerkogel(), warte, 7.1e6, t, 1));
        QCOMPARE(log.size(), 0);
        QVERIFY(log.note(feuerkogel(), hears(5), 7.1e6, t, 1));
        QCOMPARE(log.size(), 1);
    }

    void jeSendungEinmalUndDerBestwertSteigt()
    {
        KiwiHeardLog log;
        const QDateTime t0 = QDateTime(QDate(2026, 12, 6), QTime(9, 51), QTimeZone::UTC);
        // Dieselbe Sendung, jede Sekunde erneut gemeldet: zaehlt einmal.
        log.note(feuerkogel(), hears(5), 7.1e6, t0, 1);
        log.note(feuerkogel(), hears(5), 7.1e6, t0.addSecs(1), 1);
        log.note(feuerkogel(), hears(7), 7.1e6, t0.addSecs(2), 1);
        KiwiHeardEntry e = log.entry(feuerkogel().endpoint);
        QCOMPARE(e.count, 1);
        QCOMPARE(e.bestSUnits, 7);
        // Zweite Sendung, schwaecher: zaehlt, Bestwert bleibt.
        const QDateTime t1 = t0.addSecs(600);
        log.note(feuerkogel(), hears(3), 14.2e6, t1, 2);
        e = log.entry(feuerkogel().endpoint);
        QCOMPARE(e.count, 2);
        QCOMPARE(e.bestSUnits, 7);
        QCOMPARE(e.firstUtc, t0);
        QCOMPARE(e.lastUtc, t1);
        QCOMPARE(e.lastFrequencyHz, 14.2e6);
    }

    void bleibtNachDemNeustart()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kiwi-gehoert.json"));
        const QDateTime t = QDateTime(QDate(2026, 12, 6), QTime(9, 51), QTimeZone::UTC);
        {
            KiwiHeardLog log(path);
            log.note(feuerkogel(), hears(6), 7.1e6, t, 1);
            KiwiHeardEntry wels;
            wels.endpoint = QStringLiteral("witikiwi.ddns.net:8073");
            wels.name = QStringLiteral("Wels");
            log.note(wels, hears(2), 7.1e6, t.addSecs(60), 2);
        }
        KiwiHeardLog wieder(path);
        QVERIFY(wieder.load());
        QCOMPARE(wieder.size(), 2);
        // Neueste zuerst.
        QCOMPARE(wieder.entries().first().name, QStringLiteral("Wels"));
        const KiwiHeardEntry e = wieder.entry(feuerkogel().endpoint);
        QCOMPARE(e.name, QStringLiteral("Feuerkogel"));
        QCOMPARE(e.bestSUnits, 6);
        QVERIFY(e.hasPosition);
        QCOMPARE(e.lat, 47.81);
        QCOMPARE(e.lastUtc, t);
        QVERIFY(!wieder.entry(QStringLiteral("witikiwi.ddns.net:8073")).hasPosition);
    }

    void fensterZeigtSieUndHoltSieZurueck()
    {
        KiwiHearingDialog dlg;
        QPushButton* b = dlg.heardButtonForTest();
        QVERIFY(b);
        QVERIFY(!b->isEnabled());
        const int vorher = dlg.mapForTest()->pointCount();

        KiwiHeardLog log;
        const QDateTime t = QDateTime(QDate(2026, 12, 6), QTime(9, 51), QTimeZone::UTC);
        log.note(feuerkogel(), hears(6), 7.1e6, t, 1);
        dlg.setHeardLog(log.entries());
        QVERIFY(b->isEnabled());
        QCOMPARE(b->text(), QStringLiteral("Heard me (1)"));
        // Auf der Karte als Punkt, auch ohne offenen Kiwi.
        QCOMPARE(dlg.mapForTest()->pointCount(), vorher + 1);

        const QString text = KiwiHearingDialog::heardEntryText(log.entry(feuerkogel().endpoint));
        QVERIFY2(text.contains(QStringLiteral("Feuerkogel")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("12 km")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("06.12.2026 09:51 UTC")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("7.100 MHz")), qPrintable(text));

        // Klick auf den Kartenpunkt fordert den Kiwi wieder an.
        QSignalSpy spy(&dlg, &KiwiHearingDialog::heardKiwiRequested);
        emit dlg.mapForTest()->pointClicked(QStringLiteral("heard:") + feuerkogel().endpoint);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.first().first().toString(), feuerkogel().endpoint);
    }
};

QTEST_MAIN(TstKiwiHeardLog)
#include "tst_kiwi_heard_log.moc"
