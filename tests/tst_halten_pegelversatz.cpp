// =================================================================
// tests/tst_halten_pegelversatz.cpp  (Longpath)
// =================================================================
//
// Longpath-original test.
//
// Betreiber, 2026-11-28: mit „Hold RX picture on TX" stieg beim Senden
// die gezeichnete Spektrumlinie um rund 30 dB, obwohl das gehaltene
// Empfangsbild im Protokoll gleich blieb. Ursache: die Daempfung
// schaltet bei MoxController::hardwareFlipped um, RadioModel meldet den
// neuen Messversatz -- und das Spektrum erfaehrt erst aus
// moxStateChanged, also nach der RF-Verzoegerung, dass gesendet wird.
//
// Der Prueflauf faehrt darum den echten MoxController und verbindet ihn
// wie MainWindow; nur die Daempfung ist durch zwei feste Werte ersetzt.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-28 -- Created for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude.
// =================================================================

#include <QtTest/QtTest>

#include <QFile>
#include <QStandardPaths>

#include "core/MoxController.h"
#include "gui/SpectrumWidget.h"

using namespace Longpath;

namespace {
constexpr float kEmpfang = 0.98f;  // Versatz im Empfang (Werkseichung)
constexpr float kSenden  = 30.0f;  // Versatz mit 31 dB Daempfung, geklemmt

void verdrahte(MoxController& mox, SpectrumWidget& w)
{
    // Wie MainWindow::wireImdOverlayForPan.
    QObject::connect(&mox, &MoxController::moxChanging,
                     &w, &SpectrumWidget::onMoxChanging);
    QObject::connect(&mox, &MoxController::moxStateChanged,
                     &w, &SpectrumWidget::setMoxOverlay, Qt::QueuedConnection);
    // Wie StepAttenuatorController -> rxMeterOffsetChanged -> MainWindow.
    QObject::connect(&mox, &MoxController::hardwareFlipped, &w,
                     [&w](bool tx) {
                         w.setDbmCalOffset(tx ? kSenden : kEmpfang,
                                           /*merken=*/false);
                     },
                     Qt::QueuedConnection);
}
} // namespace

class TstHaltenPegelversatz : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void beimHaltenBleibtDerEmpfangsversatz()
    {
        SpectrumWidget w;
        MoxController mox;
        verdrahte(mox, w);
        w.setHoldReceivePictureOnTx(true);
        w.setDbmCalOffset(kEmpfang, false);

        for (int durchgang = 0; durchgang < 2; ++durchgang) {
            mox.setMox(true);
            // Schon vor dem Ende der RF-Verzoegerung darf nichts springen.
            QCoreApplication::processEvents();
            QCOMPARE(w.dbmCalOffset(), kEmpfang);
            QTest::qWait(150);
            QCOMPARE(w.dbmCalOffset(), kEmpfang);

            mox.setMox(false);
            QTest::qWait(150);
            QCOMPARE(w.dbmCalOffset(), kEmpfang);
        }
    }

    // Losgelassen, bevor die RF-Verzoegerung um ist: kein wartender
    // Sendewert darf spaeter auftauchen.
    void kurzesAntippenHinterlaesstNichts()
    {
        SpectrumWidget w;
        MoxController mox;
        verdrahte(mox, w);
        w.setHoldReceivePictureOnTx(true);
        w.setDbmCalOffset(kEmpfang, false);

        mox.setMox(true);
        QCoreApplication::processEvents();
        mox.setMox(false);
        QTest::qWait(150);
        QCOMPARE(w.dbmCalOffset(), kEmpfang);

        mox.setMox(true);
        QTest::qWait(150);
        mox.setMox(false);
        QTest::qWait(150);
        QCOMPARE(w.dbmCalOffset(), kEmpfang);
    }

    // Gegenseite: ohne Halten wird das Sendesignal live gezeigt, dort
    // gehoert die Daempfung in den Versatz.
    void ohneHaltenFolgtDerVersatzDerDaempfung()
    {
        SpectrumWidget w;
        MoxController mox;
        verdrahte(mox, w);
        w.setHoldReceivePictureOnTx(false);
        w.setDbmCalOffset(kEmpfang, false);

        mox.setMox(true);
        QTest::qWait(150);
        QCOMPARE(w.dbmCalOffset(), kSenden);
        mox.setMox(false);
        QTest::qWait(150);
        QCOMPARE(w.dbmCalOffset(), kEmpfang);
    }

    // Was der Bediener in Setup > Display stellt, gilt auch beim Senden.
    void dieEinstellungDesBedienersGiltSofort()
    {
        SpectrumWidget w;
        w.setHoldReceivePictureOnTx(true);
        w.setMoxOverlay(true);
        w.setDbmCalOffset(4.5f);
        QCOMPARE(w.dbmCalOffset(), 4.5f);
    }

    // Die Verdrahtung im Hauptfenster, am Quelltext geprueft.
    void dasHauptfensterKuendigtDasSendenAn()
    {
        const QString wurzel = qEnvironmentVariable("LONGPATH_SOURCE_DIR");
        QVERIFY2(!wurzel.isEmpty(),
                 "LONGPATH_SOURCE_DIR fehlt -- ueber ctest starten");
        QFile f(wurzel + QStringLiteral("/src/gui/MainWindow.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly), "MainWindow.cpp nicht lesbar");
        QVERIFY(QString::fromUtf8(f.readAll())
                    .contains(QStringLiteral("&SpectrumWidget::onMoxChanging")));
    }
};

QTEST_MAIN(TstHaltenPegelversatz)
#include "tst_halten_pegelversatz.moc"
