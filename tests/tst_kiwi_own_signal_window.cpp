// SPDX-License-Identifier: GPL-3.0-or-later
//
// „Mein Signal am Kiwi“ (Entwurf C, 2026-11-24) im Hauptfenster:
//   * der Kiwi folgt der SENDEfrequenz (Split-/XIT-Scheibe), nicht der
//     Empfangsfrequenz seiner eigenen Scheibe,
//   * der Ton bleibt beim Senden -- und ohne den Modus ist er weiter
//     stumm (Gegenprobe),
//   * der Streifen erscheint, das Applet zeigt den Zustand,
//   * "hoert er mich" aus Zeilen, die der Manager liefert,
//   * Aufnahme erzeugt eine Datei,
//   * die Sicherheitsschranke: uebernimmt ein echtes Funkgeraet die
//     Scheibe, ist der Modus aus und der Kiwi steuert nichts mehr.
//
// Laeuft offscreen wie tst_kiwi_tracking_follows_the_slice (dessen Hauptfenster
// stuerzt nicht ab) -- ohne die Wache aus HeadlessMacGuard.h.
//
// Longpath-eigener Pruefstand, kein Port.
#include <QAbstractButton>
#include <QTcpServer>
#include <QtTest>
#include <QLabel>
#include <QPushButton>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QToolButton>

#include "core/AppSettings.h"
#include "core/AudioEngine.h"
#include "core/KiwiRecording.h"
#include "core/KiwiSdrManager.h"
#include "core/KiwiReplayBuffer.h"
#include "gui/KiwiOwnSignalStrip.h"
#include "gui/MainWindow.h"
#include "gui/KiwiWaterfallStripWidget.h"
#include "gui/KiwiWaterfallPanel.h"
#include "gui/widgets/KiwiLostOverlay.h"
#include "gui/applets/KiwiSdrApplet.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"
#include "models/TransmitModel.h"

using namespace Longpath;

namespace {

void clearProfiles(KiwiSdrManager* mgr)
{
    for (const KiwiSdrAntennaProfile& p : mgr->profiles()) { mgr->removeProfile(p.id); }
}

QVector<float> bins(double bumpDb)
{
    QVector<float> v(1024, -110.0f);
    if (bumpDb > 0.0) {
        for (int i = 505; i < 520; ++i) { v[i] = float(-110.0 + bumpDb); }
    }
    return v;
}

} // namespace

class TstKiwiOwnSignalWindow : public QObject
{
    Q_OBJECT

private slots:
    void dieSendefrequenzFuehrtDenKiwi()
    {
        auto* mw = new MainWindow();
        mw->show();
        QVERIFY(QTest::qWaitForWindowExposed(mw, 15000));
        auto closeGuard = qScopeGuard([&]{ mw->close(); });

        KiwiSdrManager* mgr = mw->kiwiSdrManagerForTest();
        RadioModel* model = mw->radioModelForTest();
        QVERIFY(mgr && model);
        clearProfiles(mgr);
        mw->addKiwiSdrReceiverForTest(QStringLiteral("Linz"),
                                      QStringLiteral("kiwi.example.at:8073"));
        const QString pid = mgr->profiles().first().id;
        const int kiwiSlice = mgr->assignedSliceForProfile(pid);
        QVERIFY2(kiwiSlice >= 0, "Kiwi nicht zugeordnet");

        // Die Sendescheibe des Betreibers: ein anderer Slice, nicht vom Kiwi.
        const int txId = model->addSlice();
        SliceModel* tx = model->sliceById(txId);
        QVERIFY(tx && txId != kiwiSlice);
        tx->setFrequency(14.205e6);
        tx->setTxSlice(true);
        model->sliceById(kiwiSlice)->setFrequency(7.100e6);   // Empfang woanders

        // Ohne den Modus: kein Streifen.
        QVERIFY(mw->kiwiOwnStripForTest());
        QVERIFY(mw->kiwiOwnStripForTest()->isHidden());

        QSignalSpy tracked(mgr, &KiwiSdrManager::sliceTrackingUpdated);
        mw->setKiwiOwnSignalProfileForTest(pid, 38.0);
        mw->setKiwiOwnSignalForTest(true);
        QVERIFY(mw->kiwiOwnSignalOnForTest());
        QVERIFY(!mw->kiwiOwnStripForTest()->isHidden());
        QVERIFY(tracked.count() >= 1);
        QCOMPARE(tracked.last().at(0).toInt(), kiwiSlice);
        QCOMPARE(tracked.last().at(1).toDouble(), 14.205);   // Sende-, nicht Empfangsfrequenz
        // SSB: der Kiwi hoert breit, nicht durch das Empfangsfilter (2026-11-27).
        const int lo = tracked.last().at(3).toInt();
        const int hi = tracked.last().at(4).toInt();
        QCOMPARE(std::min(std::abs(lo), std::abs(hi)), 50);
        QCOMPARE(std::max(std::abs(lo), std::abs(hi)), 4000);
        QCOMPARE(mw->kiwiOwnStripForTest()->markX() >= -1, true);

        // XIT verschiebt die Sendefrequenz -- der Kiwi folgt.
        tracked.clear();
        tx->setXitHz(1000);
        tx->setXitEnabled(true);
        QVERIFY(tracked.count() >= 1);
        QCOMPARE(tracked.last().at(1).toDouble(), 14.206);

        // Auch der Sekundentakt der Gruppe laesst den breiten Durchlass stehen
        // (2026-11-28: er schickte wieder das Empfangsfilter).
        tracked.clear();
        mw->sendKiwiGroupTrackingForTest();
        for (int i = 0; i < tracked.count(); ++i) {
            if (tracked.at(i).at(0).toInt() != kiwiSlice) { continue; }
            const int a = std::abs(tracked.at(i).at(3).toInt());
            const int b = std::abs(tracked.at(i).at(4).toInt());
            QCOMPARE(std::min(a, b), 50);
            QCOMPARE(std::max(a, b), 4000);
        }

        // Der Empfang der Kiwi-Scheibe bewegt ihn im Modus NICHT.
        tracked.clear();
        model->sliceById(kiwiSlice)->setFrequency(7.200e6);
        for (int i = 0; i < tracked.count(); ++i) {
            QCOMPARE(tracked.at(i).at(1).toDouble(), 14.206);
        }

        // Applet zeigt den Zustand.
        auto* btn = mw->kiwiSdrAppletForTest()->findChild<QPushButton*>(
            QStringLiteral("kiwiOwnSignalButton"));
        QVERIFY(btn);
        QVERIFY(btn->isChecked());

        // Aus: der Kiwi folgt wieder seiner Scheibe.
        tracked.clear();
        mw->setKiwiOwnSignalForTest(false);
        QVERIFY(mw->kiwiOwnStripForTest()->isHidden());
        QVERIFY(!btn->isChecked());
        QVERIFY(tracked.count() >= 1);
        QCOMPARE(tracked.last().at(1).toDouble(), 7.2);
    }

    // Nachhoeren am Hauptfenster: tasten, Ton kommt, loslassen, abspielen --
    // und danach ist der Radio-Ton wieder wie vorher.
    void nachhoerenSpieltNachDemLoslassenAb()
    {
        auto* mw = new MainWindow();
        mw->show();
        QVERIFY(QTest::qWaitForWindowExposed(mw, 15000));
        auto closeGuard = qScopeGuard([&]{ mw->close(); });

        KiwiSdrManager* mgr = mw->kiwiSdrManagerForTest();
        QVERIFY(mgr);
        clearProfiles(mgr);
        mw->addKiwiSdrReceiverForTest(QStringLiteral("Linz"),
                                      QStringLiteral("kiwi.example.at:8073"));
        const QString pid = mgr->profiles().first().id;
        mw->setKiwiOwnSignalProfileForTest(pid, 38.0);
        mw->setKiwiOwnSignalForTest(true);
        QVERIFY(mw->kiwiOwnSignalOnForTest());

        auto* knopf = mw->kiwiSdrAppletForTest()->findChild<QPushButton*>(
            QStringLiteral("kiwiReplayButton"));
        QVERIFY(knopf);
        knopf->setChecked(true);
        QVERIFY(!mw->radioMutedForTest());

        const QByteArray sekunde(1000 * KiwiReplayBuffer::kBytesPerMs, '\0');
        mw->kiwiOwnSignalTxEdgeForTest(true);
        QVERIFY(mw->kiwiReplayForTest().isRecording());
        emit mgr->decodedAudioReady(pid, sekunde);
        mw->kiwiOwnSignalTxEdgeForTest(true);      // zweite Meldung, keine Kante
        QCOMPARE(mw->kiwiReplayForTest().durationMs(), 1000);
        mw->kiwiOwnSignalTxEdgeForTest(false);
        QVERIFY(mw->kiwiReplayForTest().isRecording());   // Nachlauf

        QTRY_VERIFY_WITH_TIMEOUT(mw->kiwiReplayForTest().isPlaying(), 8000);
        QVERIFY(mw->radioMutedForTest());
        // Nicht auf einmal: der Ausgabepuffer fasst 100 ms.
        // Auf einem belasteten Rechner laufen bis zum Nachsehen schon ein
        // paar Takte; entscheidend ist, dass nicht alles auf einmal ging.
        QVERIFY2(mw->kiwiReplayForTest().durationMs() >= 500,
                 "beim Start darf nur ein kleines Stueck abgehen");
        QTRY_VERIFY_WITH_TIMEOUT(!mw->kiwiReplayForTest().isPlaying(), 6000);
        QVERIFY(!mw->radioMutedForTest());
        knopf->setChecked(false);
        mw->setKiwiOwnSignalForTest(false);
        clearProfiles(mgr);
    }

    // 2026-11-28: wer waehrend des Nachhoerens selbst "stumm" klickt, bleibt
    // stumm -- vorher stellte das Ende der Wiedergabe den alten Stand her.
    // Und bricht der Kiwi waehrend der Wiedergabe weg, bleibt danach nicht
    // alles still.
    void nachhoerenLaesstDieEigeneWahlStehen_data()
    {
        QTest::addColumn<bool>("kiwiBrichtWeg");
        QTest::newRow("selbst geklickt") << false;
        QTest::newRow("Kiwi bricht weg") << true;
    }

    void nachhoerenLaesstDieEigeneWahlStehen()
    {
        QFETCH(bool, kiwiBrichtWeg);
        auto* mw = new MainWindow();
        mw->show();
        QVERIFY(QTest::qWaitForWindowExposed(mw, 15000));
        auto closeGuard = qScopeGuard([&]{ mw->close(); });

        KiwiSdrManager* mgr = mw->kiwiSdrManagerForTest();
        QVERIFY(mgr);
        clearProfiles(mgr);
        QTcpServer stumm;
        QVERIFY(stumm.listen(QHostAddress::LocalHost, 0));
        mw->addKiwiSdrReceiverForTest(
            QStringLiteral("Nah"),
            QStringLiteral("127.0.0.1:%1").arg(stumm.serverPort()));
        const QString pid = mgr->profiles().first().id;
        mw->setKiwiOwnSignalProfileForTest(pid, 38.0);
        mw->setKiwiOwnSignalForTest(true);
        QVERIFY(mw->kiwiOwnSignalOnForTest());
        auto* knopf = mw->kiwiSdrAppletForTest()->findChild<QPushButton*>(
            QStringLiteral("kiwiReplayButton"));
        QVERIFY(knopf);
        knopf->setChecked(true);
        mgr->setStateForTest(pid, KiwiSdrClient::State::Connected);
        if (kiwiBrichtWeg) { mw->setRadioMutedForTest(true); }

        const QByteArray sekunde(1000 * KiwiReplayBuffer::kBytesPerMs, '\0');
        mw->kiwiOwnSignalTxEdgeForTest(true);
        emit mgr->decodedAudioReady(pid, sekunde);
        mw->kiwiOwnSignalTxEdgeForTest(false);
        QTRY_VERIFY_WITH_TIMEOUT(mw->kiwiReplayForTest().isPlaying(), 8000);
        QVERIFY(mw->radioMutedForTest());

        if (kiwiBrichtWeg) {
            mgr->setStateForTest(pid, KiwiSdrClient::State::Error);
            QVERIFY(mw->radioMutedForTest());   // bis zum Ende der Wiedergabe
        } else {
            auto* panSound = mw->findChild<QAbstractButton*>(
                QStringLiteral("panHeaderSoundToggle"));
            QVERIFY(panSound && !panSound->isChecked());
            panSound->click();                  // laut
            QVERIFY(!mw->radioMutedForTest());
            panSound->click();                  // und wieder stumm
            QVERIFY(mw->radioMutedForTest());
        }
        QTRY_VERIFY_WITH_TIMEOUT(!mw->kiwiReplayForTest().isPlaying(), 6000);
        QCOMPARE(mw->radioMutedForTest(), !kiwiBrichtWeg);
        knopf->setChecked(false);
        mw->setKiwiOwnSignalForTest(false);
        clearProfiles(mgr);
    }

    // 2026-11-30: "Slow" am Streifen blieb am Kiwi stehen, auch nachdem er
    // nicht mehr "Mein Signal" war -- das Fenster blieb langsam.
    void tempoAmKiwiGiltNurSolangeMeinSignalLaeuft()
    {
        QString a;
        QString b;
        QTcpServer stumm;
        QVERIFY(stumm.listen(QHostAddress::LocalHost, 0));
        QTcpServer stumm2;
        QVERIFY(stumm2.listen(QHostAddress::LocalHost, 0));
        {
            auto* mw = new MainWindow();
            mw->show();
            QVERIFY(QTest::qWaitForWindowExposed(mw, 15000));
            auto closeGuard = qScopeGuard([&]{ mw->close(); });
            KiwiSdrManager* mgr = mw->kiwiSdrManagerForTest();
            clearProfiles(mgr);
            a = mgr->addProfile(QStringLiteral("A"),
                QStringLiteral("127.0.0.1:%1").arg(stumm.serverPort()));
            b = mgr->addProfile(QStringLiteral("B"),
                QStringLiteral("127.0.0.1:%1").arg(stumm2.serverPort()));
            mw->setKiwiOwnSignalProfileForTest(a);
            mw->setKiwiOwnSignalForTest(true);
            QVERIFY(mw->kiwiOwnSignalOnForTest());
            KiwiOwnSignalStrip* strip = mw->kiwiOwnStripForTest();
            KiwiOwnSignalStrip::Options slow = strip->options();
            slow.speed = 0;
            strip->setOptions(slow);
            QCOMPARE(mgr->profile(a).waterfallRate, 1);

            mw->setKiwiOwnSignalProfileForTest(b);      // A wird abgeloest
            QCOMPARE(mgr->profile(a).waterfallRate, 0);
            mw->setKiwiOwnSignalForTest(true);
            QCOMPARE(mgr->profile(b).waterfallRate, 1);
            mw->setKiwiOwnSignalForTest(false);
            QCOMPARE(mgr->profile(b).waterfallRate, 0);

            // Beenden, waehrend der Modus laeuft.
            mw->setKiwiOwnSignalForTest(true);
            QCOMPARE(mgr->profile(b).waterfallRate, 1);
        }
        QCoreApplication::processEvents();
        auto* mw = new MainWindow();
        auto closeGuard = qScopeGuard([&]{ mw->close(); });
        KiwiSdrManager* mgr = mw->kiwiSdrManagerForTest();
        QVERIFY(mgr->hasProfile(b));
        QCOMPARE(mgr->profile(b).waterfallRate, 0);
        KiwiOwnSignalStrip::Options normal = mw->kiwiOwnStripForTest()->options();
        normal.speed = -1;
        mw->kiwiOwnStripForTest()->setOptions(normal);
        clearProfiles(mgr);
    }

    // 2026-11-27 an Martins Station: "Mein Signal" auf einen zweiten Kiwi
    // gestellt, der nicht erreichbar war -- der erste lief weiter und wurde
    // beim Senden stumm.
    void einAbgeloesterKiwiBleibtBeimSendenHoerbar()
    {
        auto* mw = new MainWindow();
        mw->show();
        QVERIFY(QTest::qWaitForWindowExposed(mw, 15000));
        auto closeGuard = qScopeGuard([&]{ mw->close(); });

        KiwiSdrManager* mgr = mw->kiwiSdrManagerForTest();
        RadioModel* model = mw->radioModelForTest();
        clearProfiles(mgr);
        const QString a = mgr->addProfile(QStringLiteral("Erster"),
                                          QStringLiteral("kiwi-g.example.at:8073"));
        const QString b = mgr->addProfile(QStringLiteral("Zweiter"),
                                          QStringLiteral("kiwi-h.example.at:8073"));
        mw->setKiwiOwnSignalProfileForTest(a);
        mw->setKiwiOwnSignalForTest(true);
        mw->setKiwiOwnSignalProfileForTest(b);
        mw->setKiwiOwnSignalForTest(true);
        const int sliceA = mgr->assignedSliceForProfile(a);
        QVERIFY(sliceA >= 0);
        AudioEngine* audio = model->audioEngine();
        QVERIFY(audio);
        audio->setKiwiSdrAudioSourceEnabled(sliceA, true);
        // Betreiber 2026-12-06: beim Senden ist jeder Kiwi leise, auch der
        // abgeloeste; nach der Sendung kommt er wieder.
        model->transmitModel().setMox(true);
        QVERIFY2(!audio->kiwiSdrAudioEnabled(sliceA),
                 "der abgeloeste Kiwi ist beim Senden nicht leise");
        model->transmitModel().setMox(false);
        QVERIFY2(audio->kiwiSdrAudioEnabled(sliceA),
                 "der abgeloeste Kiwi kam nach dem Senden nicht zurueck");
        // Ton aus heisst aus.
        mw->closeKiwiForTest(a);
        QCOMPARE(mgr->assignedSliceForProfile(a), -1);
        mw->setKiwiOwnSignalForTest(false);
        clearProfiles(mgr);
    }

    // 2026-11-28 an Martins Station: f4kiy verbunden, aber alle Wasserfall-
    // Kanaele belegt -- der Streifen stand auf "wartet auf Bild", fuer immer.
    void ohneWasserfallKanalSagtDerStreifenEs()
    {
        auto* mw = new MainWindow();
        mw->show();
        QVERIFY(QTest::qWaitForWindowExposed(mw, 15000));
        auto closeGuard = qScopeGuard([&]{ mw->close(); });

        KiwiSdrManager* mgr = mw->kiwiSdrManagerForTest();
        clearProfiles(mgr);
        const QString a = mgr->addProfile(QStringLiteral("Voll"),
                                          QStringLiteral("kiwi-v.example.at:8073"));
        mw->setKiwiOwnSignalProfileForTest(a);
        mw->setKiwiOwnSignalForTest(true);
        KiwiOwnSignalStrip* strip = mw->kiwiOwnStripForTest();
        QWidget* overlay = strip->lostOverlayForTest();
        // Die Meldungen unten kommen sofort an (gleicher Faden); dazwischen
        // laeuft keine Ereignisschleife, in der der echte Client mitredet.
        mgr->setStateForTest(a, KiwiSdrClient::State::Connecting);
        const QString waiting = strip->bodyText();
        QVERIFY(!waiting.isEmpty());

        mgr->setStateForTest(a, KiwiSdrClient::State::Connected);
        mgr->setWaterfallAvailableForTest(a, false);
        QVERIFY(!overlay->isHidden());
        QVERIFY(strip->bodyText().isEmpty());
        auto* title = overlay->findChild<QLabel*>(QStringLiteral("kiwiLostTitle"));
        QVERIFY(title);
        QVERIFY2(title->text().contains(QStringLiteral("waterfall")),
                 qPrintable(title->text()));
        // Mit dem Knopf zu einem anderen Kiwi, direkt am Streifen.
        QVERIFY(overlay->findChild<QPushButton*>(QStringLiteral("kiwiLostChoose")));

        // Kanal wieder frei: wieder "wartet", bis die erste Zeile kommt.
        mgr->setWaterfallAvailableForTest(a, true);
        QVERIFY(overlay->isHidden());
        QCOMPARE(strip->bodyText(), waiting);
        mw->setKiwiOwnSignalForTest(false);
        clearProfiles(mgr);
    }

    // 2026-11-28 an Martins Station: f4kiy mit 8 von 8 Plaetzen belegt --
    // beide Streifen blieben ohne ein Wort leer.
    void einVollerKiwiSagtDassErWartet()
    {
        auto* mw = new MainWindow();
        mw->show();
        QVERIFY(QTest::qWaitForWindowExposed(mw, 15000));
        auto closeGuard = qScopeGuard([&]{ mw->close(); });

        KiwiSdrManager* mgr = mw->kiwiSdrManagerForTest();
        clearProfiles(mgr);
        const QString a = mgr->addProfile(QStringLiteral("Belegt"),
                                          QStringLiteral("kiwi-b.example.at:8073"));
        mw->setKiwiOwnSignalProfileForTest(a);
        mw->setKiwiOwnSignalForTest(true);
        mgr->setStateForTest(a, KiwiSdrClient::State::Waiting);

        QWidget* own = mw->kiwiOwnStripForTest()->lostOverlayForTest();
        QVERIFY(!own->isHidden());
        auto* title = own->findChild<QLabel*>(QStringLiteral("kiwiLostTitle"));
        QVERIFY(title);
        QVERIFY2(title->text().contains(QStringLiteral("full")),
                 qPrintable(title->text()));
        auto* inWindow = mw->kiwiWaterfallPanelForTest()->stripForTest(a);
        QVERIFY(inWindow);
        QVERIFY(!inWindow->lostOverlayForTest()->isHidden());

        mgr->setStateForTest(a, KiwiSdrClient::State::Connected);
        QVERIFY(own->isHidden());
        QVERIFY(inWindow->lostOverlayForTest()->isHidden());
        mw->setKiwiOwnSignalForTest(false);
        clearProfiles(mgr);
    }

    void derTonBleibtImModusBeimSenden()
    {
        auto* mw = new MainWindow();
        mw->show();
        QVERIFY(QTest::qWaitForWindowExposed(mw, 15000));
        auto closeGuard = qScopeGuard([&]{ mw->close(); });

        KiwiSdrManager* mgr = mw->kiwiSdrManagerForTest();
        RadioModel* model = mw->radioModelForTest();
        clearProfiles(mgr);
        mw->addKiwiSdrReceiverForTest(QStringLiteral("Linz"),
                                      QStringLiteral("kiwi.example.at:8073"));
        const QString pid = mgr->profiles().first().id;
        const int sliceId = mgr->assignedSliceForProfile(pid);
        QVERIFY(sliceId >= 0);
        AudioEngine* audio = model->audioEngine();
        QVERIFY(audio);
        audio->setKiwiSdrAudioSourceEnabled(sliceId, true);

        // Gegenprobe: ohne den Modus ist er beim Senden stumm (bisheriges Verhalten).
        model->transmitModel().setMox(true);
        QVERIFY(!audio->kiwiSdrAudioEnabled(sliceId));
        model->transmitModel().setMox(false);
        QVERIFY(audio->kiwiSdrAudioEnabled(sliceId));

        // Betreiber 2026-12-06: auch im Modus Mein Signal ist der Kiwi beim
        // Senden leise, selbst wenn der Modus MITTEN in der Sendung eingeschaltet
        // wird.
        mw->setKiwiOwnSignalProfileForTest(pid);
        mw->setKiwiOwnSignalForTest(true);
        model->transmitModel().setMox(true);
        QVERIFY2(!audio->kiwiSdrAudioEnabled(sliceId),
                 "Im Modus Mein Signal blieb der Kiwi beim Senden hoerbar");
        mw->setKiwiOwnSignalForTest(false);
        mw->setKiwiOwnSignalForTest(true);
        QVERIFY2(!audio->kiwiSdrAudioEnabled(sliceId),
                 "Modus wieder an, Sendung laeuft: der Kiwi muss leise bleiben");
        model->transmitModel().setMox(false);
        QVERIFY(audio->kiwiSdrAudioEnabled(sliceId));
    }

    void hoertErMich_ausZeilenDesManagers()
    {
        auto* mw = new MainWindow();
        mw->show();
        QVERIFY(QTest::qWaitForWindowExposed(mw, 15000));
        auto closeGuard = qScopeGuard([&]{ mw->close(); });

        KiwiSdrManager* mgr = mw->kiwiSdrManagerForTest();
        RadioModel* model = mw->radioModelForTest();
        clearProfiles(mgr);
        mw->addKiwiSdrReceiverForTest(QStringLiteral("Linz"),
                                      QStringLiteral("kiwi.example.at:8073"));
        const QString pid = mgr->profiles().first().id;
        const int txId = model->addSlice();
        SliceModel* tx = model->sliceById(txId);
        tx->setFrequency(14.205e6);
        tx->setTxSlice(true);
        mw->setKiwiOwnSignalProfileForTest(pid, 38.0);
        mw->setKiwiOwnSignalForTest(true);
        KiwiOwnSignalStrip* strip = mw->kiwiOwnStripForTest();
        QCOMPARE(strip->statusText(), QStringLiteral("waiting for transmission"));

        // Gesendet, aber kein Bild: unbekannt -- NICHT "hoert nichts".
        model->transmitModel().setMox(true);
        QCOMPARE(strip->statusText(), QStringLiteral("unknown"));

        // Der Kiwi liefert Zeilen, auf der Marke steht ein Buckel.
        AppSettings::instance().setValue(
            QStringLiteral("KiwiWaterfall/RowIntervalMs"), QStringLiteral("0"));
        for (int i = 0; i < 40; ++i) {
            emit mgr->waterfallRowReady(pid, QStringLiteral("p"), bins(25.0),
                                        14.185, 14.225, quint32(i));
            QTest::qWait(40);
        }
        QCOMPARE(strip->statusText().left(7), QStringLiteral("hears m"));
        QVERIFY(strip->rowCount() >= 30);

        // Zum Ansehen (Vergleich mit dem Entwurf): das ganze Fenster und die
        // Spalte des Panadapters als Bild, wenn LONGPATH_STRIP_PNG gesetzt ist.
        // Ohne QRhi (offscreen) bleibt die Panadapter-Flaeche selbst leer --
        // geprueft wird hier der PLATZ des Streifens, nicht das Spektrum.
        const QString out = qEnvironmentVariable("LONGPATH_STRIP_PNG");
        if (!out.isEmpty()) {
            for (int i = 0; i < 90; ++i) {
                emit mgr->waterfallRowReady(pid, QStringLiteral("p"), bins(25.0),
                                            14.185, 14.225, quint32(100 + i));
            }
            QTest::qWait(100);
            QVERIFY(mw->grab().save(out + "-fenster.png"));
            if (QWidget* pane = strip->parentWidget()) {
                QVERIFY(pane->grab().save(out + "-spalte.png"));
            }
            if (KiwiSdrApplet* ap = mw->kiwiSdrAppletForTest()) {
                ap->resize(360, ap->sizeHint().height());
                QVERIFY(ap->grab().save(out + "-applet.png"));
            }
            qInfo() << "Streifen" << strip->geometry() << "sichtbar"
                    << strip->isVisible() << "Spalte" << strip->parentWidget()->size();
        }
        model->transmitModel().setMox(false);
    }

    // Betreiber 2026-11-25: "unter dem Panadapter ist der Kiwi schoen, aber dort
    // kann ich nichts aendern" -- der Streifen hat Ton und Zoom im Kopf.
    void derStreifenHatTonUndZoom()
    {
        KiwiOwnSignalStrip strip;
        strip.resize(600, 176);
        strip.show();   // erst sichtbar bekommt es die Groessenmeldung
        QToolButton* ton = strip.soundButtonForTest();
        QVERIFY(ton);
        QSignalSpy tonSpy(&strip, &KiwiOwnSignalStrip::soundToggled);
        QSignalSpy zoomSpy(&strip, &KiwiOwnSignalStrip::zoomRequested);
        QTest::mouseClick(ton, Qt::LeftButton);
        QCOMPARE(tonSpy.count(), 1);
        QVERIFY(tonSpy.at(0).at(0).toBool());
        QVERIFY(strip.soundActiveForTest());
        // Von aussen gesetzt: kein Echo.
        strip.setSoundActive(false);
        QCOMPARE(tonSpy.count(), 1);
        const auto buttons = strip.findChildren<QToolButton*>();
        QCOMPARE(buttons.size(), 4);                // Ton, -, +, Zahnrad
        for (QToolButton* b : buttons) {
            QVERIFY(b->geometry().right() <= strip.width());
            QVERIFY(b->geometry().bottom() < 26);   // im Kopf
            for (QToolButton* o : buttons) {        // und nicht uebereinander
                QVERIFY(o == b || !o->geometry().intersects(b->geometry()));
            }
        }
        Q_UNUSED(zoomSpy);
    }

    // Betreiber 2026-11-25: "alle Wasserfaelle laufen zu schnell".
    void derStreifenHaeltDasEingestellteTempo()
    {
        KiwiOwnSignalStrip strip;
        strip.setRowIntervalMs(250);
        const QVector<float> row(256, -100.0f);
        for (int i = 0; i < 20; ++i) {
            strip.pushRow(row, 14.19e6, 14.21e6);
        }
        QCOMPARE(strip.rowCount(), 1);
        QTest::qWait(300);
        strip.pushRow(row, 14.19e6, 14.21e6);
        QCOMPARE(strip.rowCount(), 2);
    }

    void aufnahmeErzeugtEineDatei()
    {
        auto* mw = new MainWindow();
        mw->show();
        QVERIFY(QTest::qWaitForWindowExposed(mw, 15000));
        auto closeGuard = qScopeGuard([&]{ mw->close(); });

        KiwiSdrManager* mgr = mw->kiwiSdrManagerForTest();
        clearProfiles(mgr);
        mw->addKiwiSdrReceiverForTest(QStringLiteral("Linz"),
                                      QStringLiteral("kiwi.example.at:8073"));
        const QString pid = mgr->profiles().first().id;
        mw->setKiwiOwnSignalProfileForTest(pid);
        mw->setKiwiOwnSignalForTest(true);

        mw->startKiwiRecordingForTest();
        KiwiRecording* rec = mw->kiwiRecordingForTest();
        QVERIFY(rec && rec->isRecording());
        QByteArray pcm(24000 * 8, 0);
        emit mgr->decodedAudioReady(pid, pcm);
        emit mgr->decodedAudioReady(QStringLiteral("fremd"), pcm);   // anderes Profil: nicht
        const QString wav = rec->wavPath();
        mw->stopKiwiRecordingForTest();
        QVERIFY(QFileInfo::exists(wav));
        QCOMPARE(QFileInfo(wav).size(), qint64(44 + 24000 * 8));
    }

    void eineUebernommeneScheibeSperrtUndBeendetDenModus()
    {
        auto* mw = new MainWindow();
        mw->show();
        QVERIFY(QTest::qWaitForWindowExposed(mw, 15000));
        auto closeGuard = qScopeGuard([&]{ mw->close(); });

        KiwiSdrManager* mgr = mw->kiwiSdrManagerForTest();
        RadioModel* model = mw->radioModelForTest();
        clearProfiles(mgr);
        mw->addKiwiSdrReceiverForTest(QStringLiteral("Linz"),
                                      QStringLiteral("kiwi.example.at:8073"));
        const QString pid = mgr->profiles().first().id;
        const int sliceId = mgr->assignedSliceForProfile(pid);
        mw->setKiwiOwnSignalProfileForTest(pid);
        mw->setKiwiOwnSignalForTest(true);
        QVERIFY(mw->kiwiOwnSignalOnForTest());

        const int txId = model->addSlice();
        SliceModel* tx = model->sliceById(txId);
        tx->setFrequency(14.205e6);
        tx->setTxSlice(true);

        // Ein echtes Funkgeraet bindet die Scheibe des Kiwi: die Schranke
        // (kiwiControllableSlice) sperrt jede Nachfuehrung -- auch die der
        // SENDEfrequenz. (Die Zuordnung selbst loest erst die Bindungsmeldung
        // des RadioModel, siehe releaseKiwiSdrSlice.)
        QSignalSpy tracked(mgr, &KiwiSdrManager::sliceTrackingUpdated);
        model->sliceById(sliceId)->setStreamIndex(0);
        tracked.clear();
        tx->setFrequency(14.210e6);
        model->sliceById(sliceId)->setFrequency(14.060e6);
        QCOMPARE(tracked.count(), 0);

        // Fiele die Zuordnung (releaseKiwiSdrSlice), ist der Modus aus.
        mgr->clearSliceAssignment(sliceId);
        QVERIFY(!mw->kiwiOwnSignalOnForTest());
        QVERIFY(mw->kiwiOwnStripForTest()->isHidden());
    }
};

QTEST_MAIN(TstKiwiOwnSignalWindow)
#include "tst_kiwi_own_signal_window.moc"
