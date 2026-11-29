// =================================================================
// tests/tst_real_tx_box_folgt_betriebsart.cpp  (Longpath)
// =================================================================
//
// Betreiber 2026-11-29, FLEX-8400, 80 m LSB: „signal beim aussenden
// nicht zu sehen". Der Panadapter hatte die Betriebsart nur beim Anlegen
// der Scheibe bekommen. Nach dem Wechsel auf LSB lag die live gezeichnete
// TX-Box rechts vom Traeger, die Aussendung links davon -- und links
// blieb das gehaltene Empfangsbild stehen.
//
// Echtes Hauptfenster: der Fehler sass in der Verdrahtung.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-29 — Original fuer Longpath von Martin Fischer,
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

// no-port-check: Longpath-original test file.

#include <QtTest>

#include "core/WdspTypes.h"
#include "gui/MainWindow.h"
#include "gui/SpectrumWidget.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"
#include "models/TransmitModel.h"
#include "FensterFrist.h"

using namespace Longpath;

class TestRealTxBoxFolgtBetriebsart : public QObject
{
    Q_OBJECT

private slots:

    void dieTxBoxWechseltMitDerBetriebsartDieSeite()
    {
        // Bewusst nicht abgeraeumt, wie in tst_real_mainwindow_detach.
        auto* mw = new MainWindow();
        mw->resize(1280, 800);
        mw->show();
        QVERIFY(QTest::qWaitForWindowExposed(mw, kFensterFrist));
        QTest::qWait(300);

        RadioModel* radio = mw->radioModelForTest();
        QVERIFY(radio);
        if (!radio->activeSlice()) { radio->addSlice(); }
        SliceModel* scheibe = radio->activeSlice();
        QVERIFY(scheibe);
        QCOMPARE(radio->txBoundSlice(), scheibe);
        QTest::qWait(100);
        SpectrumWidget* sw = mw->activeSpectrumWidget();
        QVERIFY(sw);

        scheibe->setDspMode(DSPMode::LSB);
        QTRY_COMPARE(sw->txMode(), DSPMode::LSB);
        scheibe->setDspMode(DSPMode::USB);
        QTRY_COMPARE(sw->txMode(), DSPMode::USB);
        scheibe->setDspMode(DSPMode::LSB);
        QTRY_COMPARE(sw->txMode(), DSPMode::LSB);

        // TUNE kommt beim Panadapter an und geht wieder weg (2026-11-29).
        radio->transmitModel().setTune(true);
        QTRY_VERIFY(sw->tuneTraeger());
        radio->transmitModel().setTune(false);
        QTRY_VERIFY(!sw->tuneTraeger());
    }
};

QTEST_MAIN(TestRealTxBoxFolgtBetriebsart)
#include "tst_real_tx_box_folgt_betriebsart.moc"
