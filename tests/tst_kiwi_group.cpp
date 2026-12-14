// SPDX-License-Identifier: GPL-3.0-or-later
//
// Wo werde ich gehoert (Entwurf B + C, 2026-11-25): die Mithoerer-Gruppe
// und ihre Kacheln. Wie bei allen Kiwi-Pruefungen wird gelesen, was am
// Bildschirm STEHT (Beschriftungen, Tabellenzellen, Knopfzustaende).

#include <QtTest>
#include <QPushButton>
#include <QTableWidget>

#include "core/KiwiGroup.h"
#include "core/KiwiOwnSignal.h"
#include "core/KiwiPublicDirectory.h"
#include "gui/KiwiHearingDialog.h"

using namespace Longpath;

namespace {

constexpr double kLo = 14185000.0;
constexpr double kHi = 14225000.0;
constexpr double kMark = 14205000.0;

QVector<float> row(double bumpDb, int seed)
{
    QVector<float> v(1024);
    const double binHz = (kHi - kLo) / 1024;
    for (int i = 0; i < 1024; ++i) {
        double d = -110.0 + ((i * 37 + seed * 11) % 7 - 3) * 0.4;
        const double f = kLo + (i + 0.5) * binHz;
        if (bumpDb > 0.0 && std::abs(f - kMark) <= 1200.0) { d += bumpDb; }
        v[i] = float(d);
    }
    return v;
}

// Eine ganze Sendung (1000..6000 ms) mit dem Signal ab 2400 ms.
void sendung(KiwiGroup& g, const QString& id, double bumpDb)
{
    int seed = 0;
    for (qint64 t = 0; t <= 900; t += 100) { g.feedRow(id, row(0, seed++), kLo, kHi, t); }
    for (qint64 t = 1100; t <= 6000; t += 100) {
        g.feedRow(id, row(t >= 2400 ? bumpDb : 0.0, seed++), kLo, kHi, t);
    }
}

KiwiGroupMember member(const char* id, double km)
{
    KiwiGroupMember m;
    m.id = QString::fromLatin1(id);
    m.name = m.id;
    m.km = km;
    return m;
}

} // namespace

class TstKiwiGroup : public QObject
{
    Q_OBJECT
private slots:
    void hoechstensFuenfInsgesamt()
    {
        KiwiGroup g;
        QCOMPARE(g.capacity(), 5);
        g.setCapacity(4);     // ein Kiwi von "Mein Signal" belegt einen Platz
        for (int i = 0; i < 4; ++i) {
            QCOMPARE(g.add(member(qPrintable(QStringLiteral("k%1").arg(i)), 100.0)),
                     KiwiGroup::AddResult::Added);
        }
        QCOMPARE(g.add(member("k9", 1.0)), KiwiGroup::AddResult::Full);
        QCOMPARE(g.add(member("k0", 1.0)), KiwiGroup::AddResult::AlreadyThere);
        QCOMPARE(g.size(), 4);
        g.setCapacity(99);                       // nie ueber fuenf
        QCOMPARE(g.capacity(), 5);
        QVERIFY(g.remove(QStringLiteral("k2")));
        QVERIFY(!g.remove(QStringLiteral("k2")));
        QCOMPARE(g.size(), 3);
    }

    void jederKiwiHatSeinUrteil()
    {
        KiwiGroup g;
        g.add(member("nah", 60.0));
        g.add(member("knapp", 800.0));
        g.add(member("tot", 7800.0));
        g.setMarkHz(kMark);
        g.txChanged(true, 1000);
        sendung(g, QStringLiteral("nah"), 30.0);
        sendung(g, QStringLiteral("knapp"), 8.0);
        sendung(g, QStringLiteral("tot"), 0.0);
        g.txChanged(false, 6000);
        QVERIFY(!g.feedRow(QStringLiteral("fremd"), row(0, 1), kLo, kHi, 100));

        const auto nah = g.result(QStringLiteral("nah"));
        const auto knapp = g.result(QStringLiteral("knapp"));
        const auto tot = g.result(QStringLiteral("tot"));
        QCOMPARE(nah.verdict, KiwiHearMeMeter::Verdict::Hears);
        QVERIFY(!KiwiGroup::isWeak(nah));
        QCOMPARE(knapp.verdict, KiwiHearMeMeter::Verdict::Hears);
        QVERIFY(KiwiGroup::isWeak(knapp));
        QCOMPARE(tot.verdict, KiwiHearMeMeter::Verdict::Nothing);

        const auto s = KiwiGroup::summarize({nah, knapp, tot}, {60.0, 800.0, 7800.0});
        QCOMPARE(s.judged, 3);
        QCOMPARE(s.hears, 2);
        QCOMPARE(s.weak, 1);
        QCOMPARE(s.nothing, 1);
        QCOMPARE(s.farthestKm, 800.0);     // der tote bei 7800 km zaehlt nicht
    }

    // Auswahl fuer die Gruppe: nah zuerst; nur Kiwis, die Programme zulassen,
    // Platz frei haben, das Band abdecken und nicht schon dabei sind.
    void auswahlNimmtNaheFreieKiwisAufDemBand()
    {
        const auto kiwi = [](const char* host, const char* grid, const char* bands,
                             int users, int usersMax, int extApi, bool offline) {
            KiwiPublicReceiver x;
            x.url = QStringLiteral("http://%1:8073").arg(QLatin1String(host));
            x.name = QLatin1String(host);
            x.grid = QLatin1String(grid);
            x.bands = QLatin1String(bands);
            x.users = users;
            x.usersMax = usersMax;
            x.extApi = extApi;
            x.offline = offline;
            return x;
        };
        QVector<KiwiPublicReceiver> liste;
        liste << kiwi("nah.example", "JN78", "0-30000000", 1, 8, 8, false)
              << kiwi("mitte.example", "JN68", "0-30000000", 0, 4, 4, false)
              << kiwi("fern.example", "IO91", "0-30000000", 0, 4, 4, false)
              << kiwi("voll.example", "JN78", "0-30000000", 8, 8, 8, false)
              << kiwi("web.example", "JN78", "0-30000000", 0, 4, 0, false)
              << kiwi("aus.example", "JN78", "0-30000000", 0, 4, 4, true)
              << kiwi("band.example", "JN78", "0-7000000", 0, 4, 4, false);

        const auto alle = kiwiPickForGroup(liste, QStringLiteral("JN78"), 14.2e6, 5, {});
        QCOMPARE(alle.size(), 3);
        QCOMPARE(kiwiEndpointOf(alle[0].receiver.url), QStringLiteral("nah.example:8073"));
        QCOMPARE(kiwiEndpointOf(alle[1].receiver.url), QStringLiteral("mitte.example:8073"));
        QCOMPARE(kiwiEndpointOf(alle[2].receiver.url), QStringLiteral("fern.example:8073"));

        QCOMPARE(kiwiPickForGroup(liste, QStringLiteral("JN78"), 14.2e6, 2, {}).size(), 2);
        // Zwei von dreien: naechster und fernster, nicht die zwei naechsten.
        const auto zwei = kiwiPickForGroup(liste, QStringLiteral("JN78"), 14.2e6, 2, {});
        QCOMPARE(kiwiEndpointOf(zwei[0].receiver.url), QStringLiteral("nah.example:8073"));
        QCOMPARE(kiwiEndpointOf(zwei[1].receiver.url), QStringLiteral("fern.example:8073"));
        QCOMPARE(kiwiPickForGroup(liste, QStringLiteral("JN78"), 14.2e6, 1, {})[0]
                     .receiver.url.contains(QStringLiteral("nah.example")), true);

        const QSet<QString> schon{QStringLiteral("nah.example:8073")};
        const auto ohneNah = kiwiPickForGroup(liste, QStringLiteral("JN78"), 14.2e6, 5, schon);
        QCOMPARE(ohneNah.size(), 2);
        QCOMPARE(kiwiEndpointOf(ohneNah[0].receiver.url), QStringLiteral("mitte.example:8073"));

        QVERIFY(kiwiPickForGroup(liste, QStringLiteral("JN78"), 14.2e6, 0, {}).isEmpty());
    }

    // Die Schaltflaechen: "Pick for me" immer da, "Restore group" nur mit
    // gespeicherten Kiwis.
    void auswahlUndWiederherstellenImFenster()
    {
        KiwiHearingDialog d;
        QVERIFY(d.pickButtonForTest());
        QVERIFY(d.restoreButtonForTest()->isHidden());
        d.setRestoreCount(0);
        QVERIFY(d.restoreButtonForTest()->isHidden());
        d.setRestoreCount(3);
        QVERIFY(!d.restoreButtonForTest()->isHidden());
        QVERIFY(d.restoreButtonForTest()->text().contains(QStringLiteral("3")));

        QSignalSpy pick(&d, &KiwiHearingDialog::pickRequested);
        QSignalSpy restore(&d, &KiwiHearingDialog::restoreRequested);
        d.pickButtonForTest()->click();
        d.restoreButtonForTest()->click();
        QCOMPARE(pick.count(), 1);
        QCOMPARE(restore.count(), 1);
    }

    void ohneBildKeinUrteil()
    {
        KiwiGroup g;
        g.add(member("a", 10.0));
        g.setMarkHz(kMark);
        g.txChanged(true, 1000);
        g.txChanged(false, 6000);        // gesendet, aber nie eine Zeile
        QCOMPARE(g.result(QStringLiteral("a")).verdict,
                 KiwiHearMeMeter::Verdict::Unknown);
        const auto s = KiwiGroup::summarize({g.result(QStringLiteral("a"))}, {10.0});
        QCOMPARE(s.judged, 0);           // Unbekanntes ist kein Befund
    }

    // Betreiber 2026-12-06: "geschwindigkeit der 4 kiwis viel zu schnell",
    // "sollte auch ein bisschen deutlich (gezoomt) sein".
    void kachelLangsamUndUmDieMarkeGezoomt()
    {
        KiwiMiniWaterfall w;
        w.resize(240, 120);
        w.setMarkHz(kMark);
        // Zehn Zeilen in 360 ms: die erste sofort, dann eine je 250 ms.
        for (int i = 0; i < 10; ++i) {
            // Ein kurzer Ruf nur in der Zeile bei 120 ms.
            w.pushRow(row(i == 3 ? 30.0 : 0.0, i), kLo, kHi, qint64(i) * 40);
        }
        QCOMPARE(w.rowCount(), 2);
        const QImage img = w.image(400);
        // Der Ruf steckt als Spitzenwert in der neuesten Zeile, an der Marke.
        QVERIFY2(qGray(img.pixel(200, 0)) > 100, qPrintable(QString::number(qGray(img.pixel(200, 0)))));

        // Ausschnitt +/- 6 kHz: ein Signal 3 kHz ueber der Marke steht bei
        // drei Vierteln der Breite (ohne Zoom laege es bei 0,575).
        KiwiMiniWaterfall z;
        z.setMarkHz(kMark);
        QVector<float> v(1024, -120.0f);
        const double binHz = (kHi - kLo) / 1024;
        for (int i = 0; i < 1024; ++i) {
            const double f = kLo + (i + 0.5) * binHz;
            if (std::abs(f - (kMark + 3000.0)) <= 300.0) { v[i] = -80.0f; }
        }
        z.pushRow(v, kLo, kHi, 0);
        const QImage zi = z.image(400);
        QVERIFY2(qGray(zi.pixel(300, 2)) > 100, qPrintable(QString::number(qGray(zi.pixel(300, 2)))));
        QVERIFY(qGray(zi.pixel(230, 2)) < 40);

        // "pixel im wasserfall": gezoomt liegen wenige Punkte im Ausschnitt
        // (hier 64 ueber 40 kHz, rund 19 sichtbar). Sie duerfen nicht als
        // breite gleichfarbige Bloecke erscheinen.
        KiwiMiniWaterfall grob;
        grob.setMarkHz(kMark);
        QVector<float> gv(64);
        for (int i = 0; i < 64; ++i) { gv[i] = -120.0f + float((i * 37) % 41); }
        grob.pushRow(gv, kLo, kHi, 0);
        const QImage gi = grob.image(400);
        // Nur helle Stellen zaehlen: unter dem Mittelwert ist alles schwarz.
        int hell = 0;
        int gleich = 0;
        for (int x = 1; x < 400; ++x) {
            if (qGray(gi.pixel(x, 2)) <= 12 || qGray(gi.pixel(x - 1, 2)) <= 12) { continue; }
            ++hell;
            if (gi.pixel(x, 2) == gi.pixel(x - 1, 2)) { ++gleich; }
        }
        QVERIFY(hell > 50);
        QVERIFY2(gleich * 4 < hell, qPrintable(QStringLiteral("%1 von %2").arg(gleich).arg(hell)));
    }

    void kachelnZeigenDasUrteilUndBehaltenDenWasserfall()
    {
        KiwiHearingDialog dlg;
        dlg.setWaterfallRowIntervalMs(0);   // hier zaehlt jede Zeile
        dlg.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dlg, 15000));

        KiwiGroup g;
        g.add(member("nah", 60.0));
        g.add(member("knapp", 800.0));
        g.add(member("tot", 7800.0));
        g.setMarkHz(kMark);
        g.txChanged(true, 1000);
        sendung(g, QStringLiteral("nah"), 30.0);
        sendung(g, QStringLiteral("knapp"), 8.0);
        sendung(g, QStringLiteral("tot"), 0.0);
        g.txChanged(false, 6000);

        QVector<KiwiHearingRow> rows;
        const struct { const char* id; double km; double lat; double lon; } pos[] = {
            {"nah", 60, 48.3, 14.3}, {"knapp", 800, 55.6, 13.0}, {"tot", 7800, 33.7, -84.4}};
        for (int i = 0; i < 3; ++i) {
            KiwiHearingRow r;
            r.id = QString::fromLatin1(pos[i].id);
            r.name = r.id;
            r.km = pos[i].km;
            r.lat = pos[i].lat; r.lon = pos[i].lon; r.hasPosition = true;
            r.connected = true;
            r.stateText = QStringLiteral("connected");
            r.result = g.result(r.id);
            r.primary = (i == 0);
            rows.append(r);
        }
        dlg.setSlotsFree(2);
        dlg.setRows(rows);
        QCOMPARE(dlg.tileCount(), 3);
        QVERIFY2(dlg.tileVerdictText(QStringLiteral("nah")).contains(QStringLiteral("S")),
                 qPrintable(dlg.tileVerdictText(QStringLiteral("nah"))));
        QVERIFY(dlg.tileVerdictText(QStringLiteral("nah")).startsWith(QStringLiteral("hears me")));
        QVERIFY(dlg.tileVerdictText(QStringLiteral("knapp")).startsWith(QStringLiteral("weak")));
        QCOMPARE(dlg.tileVerdictText(QStringLiteral("tot")), QStringLiteral("hears nothing"));
        QCOMPARE(dlg.summaryText(), QStringLiteral("2 of 3 hear me · farthest: 800 km"));
        QCOMPARE(dlg.tableForTest()->rowCount(), 3);
        QCOMPARE(dlg.tableForTest()->item(2, 3)->text(), QStringLiteral("hears nothing"));
        QCOMPARE(dlg.mapForTest()->pointCount(), 3);
        // Auch der Kiwi von "Mein Signal" laesst sich schliessen (Betreiber
        // 2026-12-06, bei "wartet auf eine Sendung" fehlte der Knopf).
        QVERIFY(!dlg.removeButtonForTest(QStringLiteral("nah"))->isHidden());
        QVERIFY(!dlg.removeButtonForTest(QStringLiteral("knapp"))->isHidden());
        // Keine abgeschnittene Beschriftung ("ufnehme", Bild 2026-12-06) --
        // mit den deutschen Woertern, die der Betreiber sieht.
        dlg.recordButtonForTest(QStringLiteral("knapp"))->setText(QStringLiteral("Aufnehmen"));
        dlg.removeButtonForTest(QStringLiteral("knapp"))->setText(QStringLiteral("Schließen"));
        dlg.refitTilesForTest();
        QTest::qWait(30);
        for (QPushButton* k : {dlg.recordButtonForTest(QStringLiteral("knapp")),
                               dlg.playButtonForTest(QStringLiteral("knapp")),
                               dlg.removeButtonForTest(QStringLiteral("knapp"))}) {
            QVERIFY2(k->width() >= k->sizeHint().width(),
                     qPrintable(k->text() + QStringLiteral(" %1 < %2").arg(k->width()).arg(k->sizeHint().width())));
        }
        QVERIFY(dlg.addButtonForTest()->isEnabled());

        // Wasserfall der Kachel ueberlebt das naechste Auffrischen.
        for (int i = 0; i < 5; ++i) {
            dlg.pushWaterfallRow(QStringLiteral("knapp"), row(8.0, i), kLo, kHi);
        }
        QCOMPARE(dlg.miniRowsForTest(QStringLiteral("knapp")), 5);
        dlg.setRows(rows);
        QCOMPARE(dlg.miniRowsForTest(QStringLiteral("knapp")), 5);
        QVERIFY(!dlg.waterfallImage(QStringLiteral("knapp")).isNull());

        // Wuensche kommen als Signale an.
        QSignalSpy rem(&dlg, &KiwiHearingDialog::removeRequested);
        QSignalSpy rec(&dlg, &KiwiHearingDialog::recordToggled);
        dlg.removeButtonForTest(QStringLiteral("tot"))->click();
        dlg.recordButtonForTest(QStringLiteral("knapp"))->click();
        QCOMPARE(rem.count(), 1);
        QCOMPARE(rem.at(0).at(0).toString(), QStringLiteral("tot"));
        dlg.removeButtonForTest(QStringLiteral("nah"))->click();
        QCOMPARE(rem.count(), 2);
        QCOMPARE(rem.at(1).at(0).toString(), QStringLiteral("nah"));
        QCOMPARE(rec.count(), 1);
        QCOMPARE(rec.at(0).at(1).toBool(), true);

        // Voll: der Plus-Knopf ist aus.
        dlg.setSlotsFree(0);
        QVERIFY(!dlg.addButtonForTest()->isEnabled());

        // Weggefallen -> Kachel weg.
        dlg.setRows({rows.first()});
        QTest::qWait(30);
        QCOMPARE(dlg.tileCount(), 1);

        const QString out = qEnvironmentVariable("LONGPATH_KIWI_HEARING_PNG");
        if (!out.isEmpty()) {
            dlg.setSlotsFree(2);
            dlg.setRows(rows);
            for (int i = 0; i < 40; ++i) {
                dlg.pushWaterfallRow(QStringLiteral("nah"), row(30.0, i), kLo, kHi);
                dlg.pushWaterfallRow(QStringLiteral("knapp"), row(8.0, i), kLo, kHi);
                dlg.pushWaterfallRow(QStringLiteral("tot"), row(0.0, i), kLo, kHi);
            }
            dlg.setMarkHz(kMark);
            QTest::qWait(50);
            dlg.grab().save(out);
        }
    }
};

QTEST_MAIN(TstKiwiGroup)
#include "tst_kiwi_group.moc"
