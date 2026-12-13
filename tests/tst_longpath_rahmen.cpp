// no-port-check: Longpath-original test.
// =================================================================
// tests/tst_longpath_rahmen.cpp  (Longpath)
// =================================================================
// Jeder Longpath-Dialog im Longpath-Rahmen (2026-12-13): rahmenlos, mit
// Titelleiste ohne Andock-Pfeil, Titel folgt, ✕ schliesst; Qt-eigene
// Dialoge bleiben unberuehrt.
//
// Modification history (Longpath):
//   2026-12-13 — Martin Fischer (OE5SOS), AI-assisted via Anthropic
//                 Claude Code.
// =================================================================

#include <QtTest>

#include "gui/LongpathRahmen.h"
#include "gui/WindowChrome.h"

#include <QDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace Longpath {
class ProbeDialog : public QDialog {
    Q_OBJECT
public:
    ProbeDialog()
    {
        setWindowTitle(QStringLiteral("Probe"));
        auto* l = new QVBoxLayout(this);
        l->addWidget(new QLabel(QStringLiteral("Inhalt"), this));
    }
};
} // namespace Longpath

using namespace Longpath;

class TstLongpathRahmen : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { qApp->installEventFilter(new LongpathRahmen(qApp)); }

    void eigenerDialogBekommtRahmen()
    {
        ProbeDialog d;
        d.resize(300, 200);
        d.show();
        QVERIFY(QTest::qWaitForWindowExposed(&d));
        QVERIFY(LongpathRahmen::hatRahmen(&d));
        QVERIFY(d.windowFlags().testFlag(Qt::FramelessWindowHint));
        auto* leiste = d.findChild<WindowTitleBar*>();
        QVERIFY(leiste != nullptr);
        QCOMPARE(leiste->y(), 0);
        QCOMPARE(leiste->width(), d.width());
        // Der Inhalt liegt unter der Leiste, nicht darunter versteckt.
        auto* inhalt = d.findChild<QLabel*>();
        QVERIFY(inhalt->mapTo(&d, QPoint(0, 0)).y() >= leiste->height());
        // Kein Andock-Pfeil an einem Dialog.
        bool pfeil = false;
        for (auto* b : leiste->findChildren<QPushButton*>()) {
            if (b->text() == QStringLiteral("↙") && b->isVisible()) { pfeil = true; }
        }
        QVERIFY(!pfeil);
        // Titel folgt.
        d.setWindowTitle(QStringLiteral("Neu"));
        QVERIFY(leiste->findChildren<QLabel*>().size() > 0);
        bool titel = false;
        for (auto* l : leiste->findChildren<QLabel*>()) { if (l->text().contains(QStringLiteral("Neu"), Qt::CaseInsensitive)) { titel = true; } }
        QVERIFY(titel);
        // ✕ schliesst.
        for (auto* b : leiste->findChildren<QPushButton*>()) {
            if (b->text() == QStringLiteral("✕")) { b->click(); }
        }
        QTRY_VERIFY(!d.isVisible());
    }

    void qtDialogeBleiben()
    {
        QMessageBox m;
        m.setText(QStringLiteral("x"));
        m.show();
        QVERIFY(QTest::qWaitForWindowExposed(&m));
        QVERIFY(!LongpathRahmen::hatRahmen(&m));
        QVERIFY(!m.windowFlags().testFlag(Qt::FramelessWindowHint));
        m.close();
    }

    void eigenerRahmenGewuenscht()
    {
        ProbeDialog d;
        d.setProperty("longpathEigenerRahmen", true);
        d.show();
        QVERIFY(QTest::qWaitForWindowExposed(&d));
        QVERIFY(!LongpathRahmen::hatRahmen(&d));
    }
};

QTEST_MAIN(TstLongpathRahmen)
#include "tst_longpath_rahmen.moc"
