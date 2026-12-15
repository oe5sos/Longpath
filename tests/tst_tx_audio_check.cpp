// no-port-check: Longpath test for code ported from NereusSDR 2026.12.1.
// =================================================================
// tests/tst_tx_audio_check.cpp  (Longpath)
// =================================================================
// TX Audio Check (2026-12-13): the MoxController gate refuses every key
// while the check runs and is not released by setMox(false); the check
// refuses to start without a radio and on the Flex; Audio Chain reports
// the check as its own state.
//
// Modification history (Longpath):
//   2026-12-13 — Martin Fischer (OE5SOS), AI-assisted via Anthropic
//                 Claude Code.
// =================================================================

#include <QtTest>

#include "core/AudioChain.h"
#include "core/MoxController.h"
#include "core/TxAudioCheck.h"
#include "core/TxChannel.h"
#include "gui/AudioChainFenster.h"
#include "models/RadioModel.h"

#include <QPushButton>

using namespace Longpath;

class TstTxAudioCheck : public QObject {
    Q_OBJECT
private slots:
    void sperreHaeltJedesTasten()
    {
        MoxController ctrl;
        ctrl.setTimerIntervals(0, 0, 0, 0, 0, 0);
        QSignalSpy abgelehnt(&ctrl, &MoxController::moxRejected);
        QVERIFY(ctrl.setAudioCheckBlocked(true));
        ctrl.setMox(true);
        QVERIFY(!ctrl.isMox());
        QCOMPARE(abgelehnt.count(), 1);
        QCOMPARE(abgelehnt.at(0).at(0).toString(),
                 QStringLiteral("Stop TX Audio Check to transmit."));
        QCOMPARE(ctrl.txRefusalReason(), QStringLiteral("Stop TX Audio Check to transmit."));
        // Loslassen der Taste gibt die Sperre NICHT frei.
        ctrl.setMox(false);
        ctrl.setMox(true);
        QVERIFY(!ctrl.isMox());
        QCOMPARE(abgelehnt.count(), 2);
        // Erst das Ende des Checks.
        QVERIFY(ctrl.setAudioCheckBlocked(false));
        ctrl.setMox(true);
        QVERIFY(ctrl.isMox());
        ctrl.setMox(false);
    }

    void startetNichtWaehrendGesendetWird()
    {
        MoxController ctrl;
        ctrl.setTimerIntervals(0, 0, 0, 0, 0, 0);
        ctrl.setMox(true);
        QVERIFY(ctrl.isMox());
        QVERIFY(!ctrl.setAudioCheckBlocked(true));
        QVERIFY(!ctrl.audioCheckBlocked());
        ctrl.setMox(false);
    }

    void ohneGeraetKeinCheck()
    {
        RadioModel model;
        QVERIFY(model.txAudioCheck() != nullptr);
        QCOMPARE(model.txAudioCheck()->starten(), QStringLiteral("no radio connected"));
        QVERIFY(!model.txAudioCheck()->laeuft());
        if (model.moxController()) { QVERIFY(!model.moxController()->audioCheckBlocked()); }
    }

    void audioChainKenntDenCheck()
    {
        TxChannel tx(1);
        const AudioChainStand s = AudioChainStand::lies(&tx, false, true);
        QCOMPARE(s.lage, AudioChainStand::Lage::Check);
        // Kanal nicht offen: Striche, keine erfundene Zahl.
        QCOMPARE(s.text(0), QStringLiteral("—"));
    }

    void fensterKnopf()
    {
        RadioModel model;
        AudioChainFenster f(&model);
        QPushButton* k = f.checkKnopfForTest();
        QVERIFY(k != nullptr);
        QCOMPARE(k->text(), QStringLiteral("Start TX Audio Check"));
        k->click();   // ohne Geraet: abgelehnt, Knopf springt zurueck
        QVERIFY(!k->isChecked());
        QCOMPARE(k->text(), QStringLiteral("Start TX Audio Check"));
    }
};

QTEST_MAIN(TstTxAudioCheck)
#include "tst_tx_audio_check.moc"
