// no-port-check: Longpath-eigener Pruefstand, nichts portiert.
// =================================================================
// tests/tst_abbau_mit_schwebendem_pan.cpp  (Longpath)
// =================================================================
//
// Ein Hauptfenster mit SCHWEBENDEM Panadapter, das ohne closeEvent()
// geloescht wird, muss das ueberleben.
//
// WIE ES GEFUNDEN WURDE (2026-11-28). Der Gesamtlauf aller Pruefstaende
// auf dem Dock-Stand fiel in 26 Faellen mit SIGSEGV um, alle beim
// Loeschen des Hauptfensters am Ende des Falls. Auf main waren dieselben
// Faelle gruen. Die Bisektion fand #491 (Werksprofile N und F): dessen
// Profil bringt einen schwebenden Panadapter mit, und ein frischer
// Pruefstand-Ordner uebernimmt es. Der Fehler selbst lag aber nicht in
// #491, sondern hier:
//
//   ~PanadapterStack()
//     -> dockAllFloatingPans()
//       -> applet->setParent(this)      // zurueck in den Stapel
//         -> QWidgetPrivate::reparentWidgetWindows
//           -> QWindow::setParent -> QWindowPrivate::create
//             -> QWidget::create <-> QWidgetPrivate::createWinId
//                ... 130 000 Rahmen tief, bis der Stapel ueberlaeuft
//
// Das Schwebefenster haengt am Hauptfenster (Qt::Window-Kind). Beim
// Abbau ist dessen natives Fenster schon weg; das Zurueckhaengen will
// es neu anlegen, das Neuanlegen braucht den Elternteil, der Elternteil
// laesst sich im Abbau nicht anlegen -- endlos.
//
// Den richtigen Weg gab es schon: shutDownFloating() haengt beim
// Beenden NICHT zurueck (Kommentar dort: zwei Abstuerze am 2026-08-22),
// sondern laesst das Fenster sein Applet mit ins Grab nehmen. Nur rief
// ihn bisher allein closeEvent() -- der Destruktor nahm den alten Weg.
//
// In der App sieht der Betreiber davon nichts: Cmd+Q beendet ueber
// exit() mitten in closeEvent, ein Destruktor laeuft nie. Wohl aber
// jeder Pruefstand, der ein Fenster loescht, und jeder Ausnahmepfad.
//
// GEGENPROBE (2026-11-28, offscreen): ohne die Behebung 3 von 3 Laeufen
// SIGSEGV, 130 671 Rahmen tief in der Schleife oben; mit ihr 3 von 3
// gruen. Im Dock-Stand liefen damit 25 der 26 abgestuerzten Pruefstaende
// wieder durch.

// =================================================================
// Modification history (Longpath):
//   2026-11-28 -- Neu. Martin Fischer, AI-assisted via Anthropic
//                 Claude (Claude Code).
// =================================================================

#include <QtTest>

#include <QPointer>

#include <QVBoxLayout>
#include <QWidget>

#include "gui/PanFloatingWindow.h"
#include "gui/PanadapterStack.h"

using namespace Longpath;

class TstAbbauMitSchwebendemPan : public QObject
{
    Q_OBJECT

private slots:
    void dasFensterUeberlebtDenAbbauMitSchwebendemPan();
};

void TstAbbauMitSchwebendemPan::dasFensterUeberlebtDenAbbauMitSchwebendemPan()
{
    // Ein schlichtes Fenster statt des ganzen MainWindow: der Fehler sitzt
    // im Stapel, und ein MainWindow mit abgeloestem Fenster faellt auf der
    // Offscreen-Plattform beim Abbau ohnehin in Qts eigenen Fehler
    // QOffscreenBackingStore::clearHash() (docs/architecture/
    // 2026-09-08-container-move-test-offscreen-teardown-segfault.md).
    // Das Schwebefenster haengt wie in der App an window() -- hier also am
    // Gastfenster, das gleich geloescht wird.
    auto* gast = new QWidget();
    auto* lage = new QVBoxLayout(gast);
    auto* stack = new PanadapterStack(gast);
    lage->addWidget(stack);
    gast->resize(900, 600);
    gast->show();
    QVERIFY(QTest::qWaitForWindowExposed(gast, 20000));

    const QStringList ids = stack->panIdsForTesting();
    QVERIFY2(!ids.isEmpty(), "Der Stapel hat keinen Panadapter");
    const QString id = ids.first();

    // Ohne Warten danach: sobald Qt das Schwebefenster einmal gemalt
    // hat, faellt der Offscreen-Abbau in QOffscreenBackingStore::
    // clearHash() (s.o.). Das Fenster steht trotzdem -- floatPanadapter()
    // legt es an und zeigt es sofort.
    stack->floatPanadapter(id);
    QVERIFY2(stack->isPanFloating(id),
             "Der Panadapter schwebt nicht -- dann prueft der Fall nichts");

    PanFloatingWindow* schwebe = stack->floatingWindowForTest(id);
    QVERIFY(schwebe);
    QPointer<PanFloatingWindow> wache(schwebe);

    // Kein Schliessen, kein Zuruecklegen -- direkt loeschen, wie ein
    // MainWindow ohne closeEvent() abgebaut wird.
    delete gast;

    // Erreicht werden ist die Aussage: ohne die Behebung laeuft der
    // Abbau in eine Endlosschleife in Qt und stirbt am Stapelueberlauf.
    QVERIFY2(wache.isNull(),
             "Das Schwebefenster lebt noch -- es haette mit abgebaut werden muessen");
}

QTEST_MAIN(TstAbbauMitSchwebendemPan)
#include "tst_abbau_mit_schwebendem_pan.moc"
