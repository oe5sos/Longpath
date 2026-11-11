// =================================================================
// tests/tst_msk144_applet.cpp  (Longpath)
// =================================================================
//
// **Erreichbar**, nicht nur gebaut.
//
// Das ist die Falle, die in diesem Baum schon einmal zugeschlagen
// hat: `WavRecorder`, `IqRecorder`, `RecordingScheduler` und
// `PlaybackRadioConnection` sind fertig, haben eigene Prüfläufe —
// und werden **nirgends im Programm erzeugt**. Jahrelang als
// „Complete" geführt (siehe die Zeile 3M in `CLAUDE.md`).
//
// MSK144 hat jetzt Dekoder, LDPC, Takt und Abgriff. Dieser Lauf
// prüft, dass davon im Programm auch etwas ankommt:
//
//  1. Das Applet wird erzeugt und ist unter seiner Kennung zu finden.
//  2. Es ist in den Datenmodi verfügbar und sonst nicht.
//  3. Es ist ab Werk AUS — MSK144 rechnet alle 0,6 s, das soll
//     niemand ungefragt mitlaufen haben.
//  4. Zeilen werden **angehängt**, nicht je Periode geräumt.
//
// Punkt 4 ist der Unterschied zum FT8-Applet, und er ist keine
// Geschmacksfrage: ein Burst um 20:14:03,4 ist nicht weniger wert,
// weil um 20:14:15 die Periode zu Ende war.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-05 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest/QtTest>

#include <QStandardPaths>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>

#include "gui/MainWindow.h"
#include "gui/applets/AppletVisibilityController.h"
#include "gui/applets/Msk144Applet.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

using namespace Longpath;

namespace {

/// Dieselbe Hilfe wie in tst_band_behaelt_digi: ohne Gerät hat das
/// Fenster keine Scheibe, also eine anlegen.
SliceModel* scheibe(MainWindow& mw)
{
    RadioModel* rm = mw.radioModelForTest();
    if (!rm) { return nullptr; }
    if (SliceModel* s = rm->activeSlice()) { return s; }
    const int id = rm->addSlice();
    rm->setActiveSlice(id);
    return rm->activeSlice();
}

} // namespace

class TstMsk144Applet : public QObject
{
    Q_OBJECT

private slots:

    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    // ── Erreichbar ────────────────────────────────────────────────

    /// Das Applet wird erzeugt. Ohne diesen Fall wäre alles darunter
    /// „gebaut, aber nicht im Programm".
    void dasAppletWirdWirklichErzeugt()
    {
        MainWindow mw;
        Msk144Applet* a = mw.msk144AppletForTest();
        QVERIFY2(a != nullptr, "MainWindow erzeugt kein Msk144Applet");
        QCOMPARE(a->appletId(), QStringLiteral("Msk144"));
    }

    /// Und die ganze Kette dahinter steht: Dekoder, Takt, Tabelle.
    void dieKetteDahinterStehtAuch()
    {
        MainWindow mw;
        Msk144Applet* a = mw.msk144AppletForTest();
        QVERIFY(a != nullptr);
        QVERIFY2(a->decoderForTest() != nullptr, "kein Dekoder");
        QVERIFY2(a->streamForTest() != nullptr, "kein Takt");
        QVERIFY2(a->tableForTest() != nullptr, "keine Tabelle");
    }

    /// Der Sichtbarkeitsregler kennt es.
    void derSichtbarkeitsreglerKenntEs()
    {
        MainWindow mw;
        AppletVisibilityController* vis = mw.appletVisibilityForTest();
        QVERIFY2(vis != nullptr, "kein Sichtbarkeitsregler");
        QVERIFY2(vis->registeredIds().contains(QStringLiteral("Msk144")),
                 "Msk144 ist nicht angemeldet -- dann steht es in keinem "
                 "Auswaehler und niemand findet es");
    }

    /// **Ab Werk AUS.** MSK144 rechnet alle 0,6 s; das soll niemand
    /// ungefragt mitlaufen haben, der kein Meteorscatter macht.
    void abWerkIstEsAus()
    {
        MainWindow mw;
        AppletVisibilityController* vis = mw.appletVisibilityForTest();
        QVERIFY(vis != nullptr);
        QVERIFY2(!vis->isVisible(QStringLiteral("Msk144")),
                 "Msk144 ist ab Werk AN -- dann rechnet es bei jedem "
                 "Betreiber mit, auch bei denen ohne Meteorscatter");
    }

    // ── Das Tor der Betriebsart ───────────────────────────────────

    /// In den Datenmodi verfügbar, sonst nicht — wie FT8.
    void esIstNurInDenDatenmodiVerfuegbar()
    {
        MainWindow mw;
        SliceModel* s = scheibe(mw);
        QVERIFY2(s != nullptr, "keine aktive Scheibe");
        AppletVisibilityController* vis = mw.appletVisibilityForTest();
        QVERIFY(vis != nullptr);

        s->setDspMode(DSPMode::USB);
        QVERIFY2(!vis->isAvailable(QStringLiteral("Msk144")),
                 "in USB verfuegbar");

        s->setDspMode(DSPMode::DIGU);
        QVERIFY2(vis->isAvailable(QStringLiteral("Msk144")),
                 "in DIGU NICHT verfuegbar -- dort wird MSK144 auf 2 m "
                 "gehoert");

        s->setDspMode(DSPMode::DIGL);
        QVERIFY2(vis->isAvailable(QStringLiteral("Msk144")),
                 "in DIGL nicht verfuegbar -- wer DIGL stellt, soll den "
                 "Dekoder so wenig verlieren wie bei FT8");

        s->setDspMode(DSPMode::CWU);
        QVERIFY2(!vis->isAvailable(QStringLiteral("Msk144")),
                 "in CWU verfuegbar");
    }

    // ── Der Entzerrer ─────────────────────────────────────────────

    /// Das Zahnrad ist da. Ohne es wäre `SetMsk144RxEqual`
    /// unerreichbar — der Entzerrer träfe trainieren und würde nie
    /// angewendet.
    void dasZahnradIstDa()
    {
        MainWindow mw;
        Msk144Applet* a = mw.msk144AppletForTest();
        QVERIFY(a != nullptr);
        QVERIFY2(a->hasExtendedSettings(),
                 "kein Zahnrad -- dann ist der Entzerrer unerreichbar");
    }

    /// Die vier Stufen kommen beim Dekoder an. 0 aus, 1 s, 2 d,
    /// 3 beide — MSHVs eigene Einteilung.
    void dieVierStufenKommenBeimDekoderAn()
    {
        MainWindow mw;
        Msk144Applet* a = mw.msk144AppletForTest();
        QVERIFY(a != nullptr);
        Msk144Decoder* d = a->decoderForTest();
        QVERIFY(d != nullptr);

        struct Fall { int stufe; bool s; bool dd; };
        const Fall faelle[4] = {{0,false,false},{1,true,false},
                                {2,false,true},{3,true,true}};
        for (const Fall& f : faelle) {
            QMetaObject::invokeMethod(a, "setzeEntzerrer",
                                      Qt::DirectConnection,
                                      Q_ARG(int, f.stufe));
            QVERIFY2(d->entzerrerAnS() == f.s && d->entzerrerAnD() == f.dd,
                     qPrintable(QStringLiteral("Stufe %1: s=%2 d=%3")
                                    .arg(f.stufe)
                                    .arg(d->entzerrerAnS())
                                    .arg(d->entzerrerAnD())));
        }
    }

    /// Und sie wird gemerkt. Ein Entzerrer, der beim nächsten Start
    /// wieder aus ist, ist keiner.
    void dieStufeWirdGemerkt()
    {
        {
            MainWindow mw;
            Msk144Applet* a = mw.msk144AppletForTest();
            QVERIFY(a != nullptr);
            QMetaObject::invokeMethod(a, "setzeEntzerrer",
                                      Qt::DirectConnection, Q_ARG(int, 3));
        }
        MainWindow mw2;
        Msk144Applet* a2 = mw2.msk144AppletForTest();
        QVERIFY(a2 != nullptr);
        Msk144Decoder* d2 = a2->decoderForTest();
        QVERIFY(d2 != nullptr);
        QVERIFY2(d2->entzerrerAnS() && d2->entzerrerAnD(),
                 "die Stufe ist beim Neustart verloren gegangen");

        // Wieder auf aus, damit der naechste Fall sauber anfaengt.
        QMetaObject::invokeMethod(a2, "setzeEntzerrer",
                                  Qt::DirectConnection, Q_ARG(int, 0));
    }

    // ── Die Tabelle sammelt, statt zu räumen ──────────────────────

    /// Drei Zeilen aus **einer** Periode stehen alle drei da. Bei
    /// Meteorscatter kommen mehrere Bursts in Sekunden.
    void dreiZeilenAusEinerPeriodeStehenAlleDa()
    {
        MainWindow mw;
        Msk144Applet* a = mw.msk144AppletForTest();
        QVERIFY(a != nullptr);
        QCOMPARE(a->zeilenImFenster(), 0);

        const QDateTime p = QDateTime::currentDateTimeUtc();
        for (int i = 0; i < 3; ++i) {
            Msk144Decode d;
            d.text = QStringLiteral("CQ OE%1ABC JN78").arg(i);
            d.tSekunden = 1.0 + i;
            d.snrDb = -10 + i;
            d.freqHz = 1500;
            d.kennung = QStringLiteral("*");
            QMetaObject::invokeMethod(a, "onZeile", Qt::DirectConnection,
                                      Q_ARG(Longpath::Msk144Decode, d),
                                      Q_ARG(QDateTime, p));
        }
        QCOMPARE(a->zeilenImFenster(), 3);
    }

    /// **Und das Periodenende räumt nicht.** Das ist der Unterschied
    /// zum FT8-Applet, und der Fall, der ihn festhält.
    void dasPeriodenendeRaeumtNicht()
    {
        MainWindow mw;
        Msk144Applet* a = mw.msk144AppletForTest();
        QVERIFY(a != nullptr);

        const QDateTime p1 = QDateTime::currentDateTimeUtc();
        Msk144Decode d;
        d.text = QStringLiteral("CQ OE5SOS JN78");
        d.tSekunden = 3.4;
        d.snrDb = -8;
        d.freqHz = 1500;
        QMetaObject::invokeMethod(a, "onZeile", Qt::DirectConnection,
                                  Q_ARG(Longpath::Msk144Decode, d),
                                  Q_ARG(QDateTime, p1));
        QCOMPARE(a->zeilenImFenster(), 1);

        // Periode vorbei, ohne Fund -- und die Zeile von vorher
        // bleibt stehen.
        QMetaObject::invokeMethod(a, "onPeriodeVorbei", Qt::DirectConnection,
                                  Q_ARG(QDateTime, p1), Q_ARG(int, 0));
        QCOMPARE(a->zeilenImFenster(), 1);

        // Zweite Periode, zweite Zeile -- jetzt sind es zwei.
        const QDateTime p2 = p1.addSecs(15);
        d.text = QStringLiteral("OE5SOS OE3ABC -12");
        QMetaObject::invokeMethod(a, "onZeile", Qt::DirectConnection,
                                  Q_ARG(Longpath::Msk144Decode, d),
                                  Q_ARG(QDateTime, p2));
        QCOMPARE(a->zeilenImFenster(), 2);
    }

    /// Die Zeit in der Tabelle ist Periodenbeginn **plus** die Lage
    /// im Fenster. Bei Meteorscatter ist genau diese Lage die halbe
    /// Information -- ohne sie weiß man nicht, wann der Burst war.
    void dieZeitIstPeriodenbeginnPlusLage()
    {
        MainWindow mw;
        Msk144Applet* a = mw.msk144AppletForTest();
        QVERIFY(a != nullptr);
        QTableWidget* t = a->tableForTest();
        QVERIFY(t != nullptr);

        const QDateTime p =
            QDateTime::fromString(QStringLiteral("2026-11-05T20:14:00Z"),
                                  Qt::ISODate);
        QVERIFY(p.isValid());

        Msk144Decode d;
        d.text = QStringLiteral("CQ OE5SOS JN78");
        d.tSekunden = 3.4;
        d.snrDb = -8;
        d.freqHz = 1500;
        QMetaObject::invokeMethod(a, "onZeile", Qt::DirectConnection,
                                  Q_ARG(Longpath::Msk144Decode, d),
                                  Q_ARG(QDateTime, p));

        QCOMPARE(t->rowCount(), 1);
        QVERIFY(t->item(0, 0) != nullptr);
        // 20:14:00 + 3,4 s = 20:14:03
        QCOMPARE(t->item(0, 0)->text(), QStringLiteral("201403"));
    }

    /// Leeren leert.
    void leerenLeert()
    {
        MainWindow mw;
        Msk144Applet* a = mw.msk144AppletForTest();
        QVERIFY(a != nullptr);

        const QDateTime p = QDateTime::currentDateTimeUtc();
        Msk144Decode d;
        d.text = QStringLiteral("CQ OE5SOS JN78");
        d.freqHz = 1500;
        QMetaObject::invokeMethod(a, "onZeile", Qt::DirectConnection,
                                  Q_ARG(Longpath::Msk144Decode, d),
                                  Q_ARG(QDateTime, p));
        QCOMPARE(a->zeilenImFenster(), 1);

        QVERIFY(a->clearForTest() != nullptr);
        a->clearForTest()->click();
        QCOMPARE(a->zeilenImFenster(), 0);
    }

    /// Eine stille Periode wird gezählt und angezeigt. Ein toter
    /// Dekoder und ein stilles Band sehen sonst gleich aus.
    void eineStillePeriodeStehtInDerStatuszeile()
    {
        MainWindow mw;
        Msk144Applet* a = mw.msk144AppletForTest();
        QVERIFY(a != nullptr);
        QVERIFY(a->statusForTest() != nullptr);

        const QDateTime p = QDateTime::currentDateTimeUtc();
        QMetaObject::invokeMethod(a, "onPeriodeVorbei", Qt::DirectConnection,
                                  Q_ARG(QDateTime, p), Q_ARG(int, 0));
        const QString eins = a->statusForTest()->text();
        QMetaObject::invokeMethod(a, "onPeriodeVorbei", Qt::DirectConnection,
                                  Q_ARG(QDateTime, p), Q_ARG(int, 0));
        const QString zwei = a->statusForTest()->text();
        QVERIFY2(eins != zwei,
                 qPrintable(QStringLiteral("die Statuszeile zaehlt nicht mit: "
                                           "blieb bei '%1'").arg(eins)));
    }
};

QTEST_MAIN(TstMsk144Applet)
#include "tst_msk144_applet.moc"
