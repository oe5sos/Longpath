// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath-original (2026-12-02). Die Rufzeichenzeile der Mitschrift:
// was der Rufzeichenleser liest, steht ueber dem Text, laesst sich
// anklicken, und der CQ-Rufer geht als Meldung hinaus.
//
// Die Regeln selbst prueft tst_rufzeichen_leser gegen das Original.
// Hier geht es um den Weg durch das Applet — den Teil, an dem "gebaut
// und unerreichbar" sonst haengt: Zeile sichtbar, Klick kommt an,
// Meldung kommt genau einmal, Schalter hinter dem ⚙ wirken.
//
// Modification history (Longpath):
//   2026-12-02 — Angelegt fuer Longpath von Martin Fischer,
//                KI-gestuetzt ueber Anthropic Claude.

#include <QtTest>

#include <QAction>
#include <QLabel>
#include <QMenu>
#include <QSignalSpy>
#include <QStandardPaths>

#include <memory>

#include "core/AppSettings.h"
#include "gui/applets/AsrApplet.h"

using namespace Longpath;

namespace {

const QString kCq = QStringLiteral("CQ contest, Whiskey Foxtrot 8 Zulu, contest");
const QString kAnrufer = QStringLiteral("Kilo 3 November Mike, you're 59 05");

QAction* schalterFuer(QMenu* menu, const QString& key)
{
    for (QAction* a : menu->actions()) {
        if (a->isCheckable() && a->data().toString() == key) { return a; }
    }
    return nullptr;
}

} // namespace

class TstAsrRufzeichenzeile : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // Nie in die echten Einstellungen schreiben.
        QStandardPaths::setTestModeEnabled(true);
    }

    void init()
    {
        auto& s = AppSettings::instance();
        s.setValue(QStringLiteral("AsrCallsigns"), QStringLiteral("True"));
        s.setValue(QStringLiteral("AsrSpotRunner"), QStringLiteral("True"));
        s.setValue(QStringLiteral("User/Callsign"), QString());
        s.setValue(QStringLiteral("AsrScpPath"), QStringLiteral("/gibt/es/nicht/MASTER.SCP"));
    }

    void dieZeileZeigtWasGelesenWurde_dasJuengsteVorn()
    {
        AsrApplet applet(nullptr);
        applet.setBekannteRufzeichen({QStringLiteral("K3NM")});
        QCOMPARE(applet.rufzeichenZeile(), QString());

        applet.verarbeite(kCq, 0.9f, 14200.0, 0.0);
        QCOMPARE(applet.rufzeichenZeile(), QStringLiteral("CQ WF8Z"));

        applet.verarbeite(kAnrufer, 0.9f, 14200.0, 10.0);
        QCOMPARE(applet.rufzeichenZeile(), QStringLiteral("K3NM ✓ · CQ WF8Z"));

        // Die zweite Lesung rueckt den Rufer wieder nach vorn, mit Zahl —
        // und er steht nur einmal da.
        applet.verarbeite(kCq, 0.9f, 14200.0, 20.0);
        QCOMPARE(applet.rufzeichenZeile(), QStringLiteral("CQ WF8Z ×2 · K3NM ✓"));

        // Und es steht wirklich im Label, nicht nur in der Abfrage.
        auto* label = applet.findChild<QLabel*>(QStringLiteral("asrCalls"));
        QVERIFY(label);
        QVERIFY(label->text().contains(QStringLiteral("href=\"WF8Z\"")));
        QVERIFY(label->text().contains(QStringLiteral("href=\"K3NM\"")));
        QVERIFY(!label->isHidden());
    }

    void einKlickGibtDasRufzeichenWeiter()
    {
        AsrApplet applet(nullptr);
        applet.verarbeite(kAnrufer, 0.9f, 14200.0, 0.0);
        QSignalSpy gewaehlt(&applet, &AsrApplet::callsignPicked);

        auto* label = applet.findChild<QLabel*>(QStringLiteral("asrCalls"));
        QVERIFY(label);
        emit label->linkActivated(QStringLiteral("K3NM"));
        QCOMPARE(gewaehlt.count(), 1);
        QCOMPARE(gewaehlt.at(0).at(0).toString(), QStringLiteral("K3NM"));
    }

    void derCqRuferWirdGenauEinmalGemeldet_derAnruferNie()
    {
        AsrApplet applet(nullptr);
        QSignalSpy spot(&applet, &AsrApplet::runnerSpotted);

        applet.verarbeite(kCq, 0.9f, 14200.0, 0.0);
        QCOMPARE(spot.count(), 0);                       // eine Lesung ist keine
        for (int i = 0; i < 4; ++i) {
            applet.verarbeite(kAnrufer, 0.9f, 14200.0, 5.0 + i);
        }
        QCOMPARE(spot.count(), 0);                       // Anrufer nie
        applet.verarbeite(kCq, 0.9f, 14200.0, 20.0);
        QCOMPARE(spot.count(), 1);
        QCOMPARE(spot.at(0).at(0).toString(), QStringLiteral("WF8Z"));
        QCOMPARE(spot.at(0).at(1).toDouble(), 14200.0);
        applet.verarbeite(kCq, 0.9f, 14200.0, 40.0);
        QCOMPARE(spot.count(), 1);                       // nicht bei jeder Lesung neu
    }

    void ohneFrequenzGibtEsKeineMeldung()
    {
        // Kein Geraet: 0 kHz. Ein Spot auf 0 MHz waere Unsinn.
        AsrApplet applet(nullptr);
        QSignalSpy spot(&applet, &AsrApplet::runnerSpotted);
        applet.verarbeite(kCq, 0.9f, 0.0, 0.0);
        applet.verarbeite(kCq, 0.9f, 0.0, 10.0);
        QCOMPARE(spot.count(), 0);
        QCOMPARE(applet.rufzeichenZeile(), QStringLiteral("CQ WF8Z ×2"));   // die Zeile schon
    }

    void einFrequenzwechselFaengtVonVornAn()
    {
        AsrApplet applet(nullptr);
        QSignalSpy spot(&applet, &AsrApplet::runnerSpotted);
        applet.verarbeite(kCq, 0.9f, 14200.0, 0.0);
        // Der Betreiber dreht weiter: die alte Station steht nicht mehr da,
        // und ihre Lesung zaehlt nicht fuer die neue Frequenz.
        applet.verarbeite(kCq, 0.9f, 14250.0, 10.0);
        QCOMPARE(spot.count(), 0);
        QCOMPARE(applet.rufzeichenZeile(), QStringLiteral("CQ WF8Z"));
        applet.verarbeite(kCq, 0.9f, 14250.0, 20.0);
        QCOMPARE(spot.count(), 1);
    }

    void dasEigeneRufzeichenIstKeinFund()
    {
        AppSettings::instance().setValue(QStringLiteral("User/Callsign"),
                                         QStringLiteral("wf8z"));
        AsrApplet applet(nullptr);
        QSignalSpy spot(&applet, &AsrApplet::runnerSpotted);
        applet.verarbeite(kCq, 0.9f, 14200.0, 0.0);
        applet.verarbeite(kCq, 0.9f, 14200.0, 10.0);
        QCOMPARE(applet.rufzeichenZeile(), QString());
        QCOMPARE(spot.count(), 0);
    }

    void dieSchalterHinterDemZahnradWirken()
    {
        AsrApplet applet(nullptr);
        std::unique_ptr<QMenu> menu(applet.baueOptionsMenue(nullptr));
        QAction* zeigen = schalterFuer(menu.get(), QStringLiteral("AsrCallsigns"));
        QAction* melden = schalterFuer(menu.get(), QStringLiteral("AsrSpotRunner"));
        QVERIFY(zeigen);
        QVERIFY(melden);
        QVERIFY(zeigen->isChecked());
        QVERIFY(melden->isChecked());

        // Meldung aus: die Zeile bleibt, der Spot nicht.
        melden->setChecked(false);
        QCOMPARE(AppSettings::instance().value(QStringLiteral("AsrSpotRunner")).toString(),
                 QStringLiteral("False"));
        QSignalSpy spot(&applet, &AsrApplet::runnerSpotted);
        applet.verarbeite(kCq, 0.9f, 14200.0, 0.0);
        applet.verarbeite(kCq, 0.9f, 14200.0, 10.0);
        QCOMPARE(spot.count(), 0);
        QCOMPARE(applet.rufzeichenZeile(), QStringLiteral("CQ WF8Z ×2"));

        // Zeile aus: sie ist weg, und es wird nichts mehr gelesen.
        auto* label = applet.findChild<QLabel*>(QStringLiteral("asrCalls"));
        QVERIFY(label);
        zeigen->setChecked(false);
        QVERIFY(label->isHidden());
        applet.verarbeite(kAnrufer, 0.9f, 14200.0, 20.0);
        QCOMPARE(applet.rufzeichenZeile(), QStringLiteral("CQ WF8Z ×2"));
    }

    void ohneMasterScpSagtDerTooltipWoSieFehlt()
    {
        AsrApplet applet(nullptr);
        auto* label = applet.findChild<QLabel*>(QStringLiteral("asrCalls"));
        QVERIFY(label);
        QVERIFY(label->toolTip().contains(QStringLiteral("/gibt/es/nicht/MASTER.SCP")));
        applet.setBekannteRufzeichen({QStringLiteral("K3NM"), QStringLiteral("WF8Z")});
        QVERIFY(label->toolTip().contains(QStringLiteral("2 calls")));
    }
};

QTEST_MAIN(TstAsrRufzeichenzeile)
#include "tst_asr_rufzeichenzeile.moc"
