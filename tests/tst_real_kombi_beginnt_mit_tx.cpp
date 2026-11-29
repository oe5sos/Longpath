// =================================================================
// tests/tst_real_kombi_beginnt_mit_tx.cpp  (Longpath)
// =================================================================
//
// Betreiber 2026-11-29: „das TX Fenster sollte immer das erste im
// Combined Fenster sein, sofern ausgewaehlt. Das wird immer benoetigt.
// Also jeder Neustart sollte dort mit TX beginnen."
//
// Echtes Hauptfenster: beim Start fuellen mehrere Wege das Feld, und der
// letzte bestimmte, welche Seite zu sehen war.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-29 — Original fuer Longpath von Martin Fischer,
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

// no-port-check: Longpath-original test file.

#include <QtTest>
#include <QApplication>
#include <QDialog>
#include <QFile>
#include <QTimer>

#include "core/AppSettings.h"
#include "gui/LayoutProfiles.h"
#include "gui/MainWindow.h"
#include "gui/applets/AppletWidget.h"
#include "gui/applets/KombiApplet.h"
#include "FensterFrist.h"

using namespace Longpath;

class TstRealKombiBeginntMitTx : public QObject
{
    Q_OBJECT

private slots:

    void nachDemStartStehtTxVorneUndIstZuSehen()
    {
        // Sein Profilsatz vom 2026-11-17: das Startprofil „Neu" fuehrt im
        // Feld RotorLog, Tx, Rx -- TX nicht vorn, RX zuletzt, und bisher
        // stand nach dem Start die zuletzt eingelegte Seite da.
        QFile vorlage(QStringLiteral(LONGPATH_TEST_DATA_DIR)
                      + QStringLiteral("/layoutprofile_ft8_tx_doppelt_2026-11-17.json"));
        QVERIFY2(vorlage.open(QIODevice::ReadOnly), "Profilsatz fehlt in tests/data");
        AppSettings::instance().setValue(LayoutProfiles::settingsKey(),
                                         QString::fromUtf8(vorlage.readAll()));
        AppSettings::instance().setValue(QStringLiteral("AppletWinRotorLogVisible"),
                                         QStringLiteral("True"));
        AppSettings::instance().setValue(QStringLiteral("RotorFloating"),
                                         QStringLiteral("True"));

        // Das Contestprogramm fragt im leeren Pruefordner nach seinen
        // Einstellungen (modaler Dialog) -- jeden gleich wieder zumachen.
        auto* zu = new QTimer(this);
        connect(zu, &QTimer::timeout, this, []() {
            if (auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
                d->reject();
            }
        });
        zu->start(100);

        // Bewusst nicht abgeraeumt, wie in tst_real_mainwindow_detach.
        auto* mw = new MainWindow();
        mw->show();
        QVERIFY(QTest::qWaitForWindowExposed(mw, kFensterFrist));
        // Raster (180 ms), Profilnachlauf (bis 3000 ms), Kombi-Fuellung.
        QTest::qWait(3500);

        KombiApplet* feld = nullptr;
        for (KombiApplet* k : KombiApplet::alle()) {
            if (k->appletId() == QStringLiteral("Kombi") && !k->istLeer()) {
                feld = k;
            }
        }
        QVERIFY2(feld, "Voraussetzung: das Combined ist gefuellt");
        const QList<QWidget*> seiten = feld->seiten();
        QStringList namen;
        for (QWidget* w : seiten) {
            auto* a = qobject_cast<AppletWidget*>(w);
            namen << (a ? a->appletId() : w->objectName());
        }
        QVERIFY2(namen.size() >= 3 && namen.contains(QStringLiteral("Rx")),
                 qPrintable(QStringLiteral("Voraussetzung: drei Seiten, "
                                           "gefunden %1").arg(namen.join(u','))));
        QCOMPARE(namen.first(), QStringLiteral("Tx"));
        QCOMPARE(feld->aktuelleSeiteForTest(), seiten.first());
    }
};

QTEST_MAIN(TstRealKombiBeginntMitTx)
#include "tst_real_kombi_beginnt_mit_tx.moc"
