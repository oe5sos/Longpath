// =================================================================
// tests/tst_real_kombi_herausziehen.cpp  (Longpath)
// =================================================================
//
// Betreiber 2026-12-01: „wenn mein ein windows in combined hineinzieht
// sollte man es auch wieder herauszeihen können".
//
// Echtes Hauptfenster. Gezogen wird an dem, was er sieht: an der PILLE in
// der Kopfzeile des Feldes. Nach dem Loslassen muss das Panel als eigenes,
// sichtbares Fenster an der Loslassstelle stehen -- auch wenn der Auswaehler
// es als ausgeschaltet fuehrt (in seinem Profil tun das TX und RX, solange
// sie im Feld liegen), und Rotor/Log muss sich danach wieder hineinziehen
// und andocken lassen.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-01 — Original fuer Longpath von Martin Fischer,
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

// no-port-check: Longpath-original test file.

#include <QtTest>
#include <QApplication>
#include <QDialog>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QTimer>

#include "gui/MainWindow.h"
#include "gui/ToolWindow.h"
#include "gui/applets/AppletFloatingWindow.h"
#include "gui/applets/AppletVisibilityController.h"
#include "gui/applets/AppletWidget.h"
#include "gui/applets/KombiApplet.h"
#include "FensterFrist.h"

using namespace Longpath;

class TstRealKombiHerausziehen : public QObject
{
    Q_OBJECT

private:
    MainWindow* m_mw{nullptr};

    static void raeumeAuf()
    {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents();
    }

    static QPushButton* pille(KombiApplet* feld, const QString& text)
    {
        QWidget* reihe = feld->kopfleistenWidget();
        raeumeAuf();
        // Lange Namen kuerzt die Pille (KombiApplet::chipNachziehen).
        const QString kurz = text.size() > 11
                                 ? text.left(10) + QStringLiteral("\u2026") : text;
        for (QPushButton* b : reihe->findChildren<QPushButton*>()) {
            if (b->text() == kurz) { return b; }
        }
        return nullptr;
    }

    static void ziehe(QPushButton* griff, const QPoint& dorthin)
    {
        const QPoint start(3, 3);
        const QPoint gStart = griff->mapToGlobal(start);
        QMouseEvent druck(QEvent::MouseButtonPress, QPointF(start), QPointF(gStart),
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(griff, &druck);
        QMouseEvent zug(QEvent::MouseMove, QPointF(start), QPointF(dorthin),
                        Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(griff, &zug);
        QMouseEvent los(QEvent::MouseButtonRelease, QPointF(start), QPointF(dorthin),
                        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(griff, &los);
        raeumeAuf();
        QTest::qWait(600);
    }

    static AppletFloatingWindow* fensterVon(const QString& id)
    {
        for (QWidget* w : QApplication::topLevelWidgets()) {
            auto* f = qobject_cast<AppletFloatingWindow*>(w);
            if (f && f->appletId() == id && f->isVisible()) { return f; }
        }
        return nullptr;
    }

    // Eine Stelle auf dem Schirm, an der kein Feld liegt.
    QPoint draussen(int dx, int dy) const
    {
        return m_mw->mapToGlobal(QPoint(dx, dy));
    }

    bool legeInsFeld(KombiApplet* feld, const QString& id)
    {
        AppletWidget* a = m_mw->appletForKeyForTest(id);
        if (!a) { return false; }
        // Wie in seinem Profil N: im Feld, im Auswaehler aus.
        m_mw->appletVisibilityForTest()->setVisible(id, false);
        if (!feld->seiten().contains(a)
            && !m_mw->waehleKombiEintragForTest(feld, a->appletTitle())) {
            return false;
        }
        raeumeAuf();
        return feld->seiten().contains(a);
    }

    void pruefeAppletHeraus(KombiApplet* feld, const QString& id, const QPoint& wo)
    {
        AppletWidget* a = m_mw->appletForKeyForTest(id);
        QVERIFY(a);
        QVERIFY2(!KombiApplet::unter(wo), "Voraussetzung: dort liegt kein Feld");
        QPushButton* griff = pille(feld, a->appletTitle());
        QVERIFY2(griff, "Voraussetzung: die Pille steht in der Kopfzeile");

        ziehe(griff, wo);

        QVERIFY2(!feld->seiten().contains(a),
                 qPrintable(id + QStringLiteral(": liegt nach dem Zug noch im Feld")));
        AppletFloatingWindow* fenster = fensterVon(id);
        QVERIFY2(fenster, qPrintable(id + QStringLiteral(
                     ": nach dem Herausziehen steht kein sichtbares Fenster da")));
        QCOMPARE(a->window(), static_cast<QWidget*>(fenster));
        QVERIFY2(a->isVisible(), qPrintable(id + QStringLiteral(": Fenster ohne Inhalt")));
        QVERIFY2(fenster->geometry().contains(wo),
                 qPrintable(QStringLiteral("%1: Fenster bei %2,%3 %4x%5, losgelassen bei %6,%7")
                                .arg(id).arg(fenster->x()).arg(fenster->y())
                                .arg(fenster->width()).arg(fenster->height())
                                .arg(wo.x()).arg(wo.y())));
        QVERIFY2(m_mw->appletVisibilityForTest()->isVisible(id),
                 qPrintable(id + QStringLiteral(
                     ": der Auswaehler fuehrt das offene Fenster als aus")));
    }

private slots:
    void initTestCase()
    {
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
        m_mw = new MainWindow();
        m_mw->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_mw, kFensterFrist));
        QTest::qWait(3500);
        QVERIFY(m_mw->kombiFeldForTest(1));
        QVERIFY(m_mw->kombiFeldForTest(2));
        QVERIFY(m_mw->appletVisibilityForTest());
    }

    // 1. Das Feld in der Spalte.
    void ausDerSpalte()
    {
        KombiApplet* feld = m_mw->kombiFeldForTest(1);
        m_mw->appletVisibilityForTest()->ensureVisible(QStringLiteral("Kombi"));
        raeumeAuf();
        QVERIFY(legeInsFeld(feld, QStringLiteral("Tx")));
        pruefeAppletHeraus(feld, QStringLiteral("Tx"), draussen(200, 300));
    }

    // 2. Das Feld als schwebendes Fenster -- so steht es bei ihm.
    void ausDemSchwebendenFeld()
    {
        KombiApplet* feld = m_mw->kombiFeldForTest(1);
        m_mw->detachAppletForTest(feld);
        raeumeAuf();
        QVERIFY2(fensterVon(QStringLiteral("Kombi")), "Voraussetzung: Combined schwebt");
        fensterVon(QStringLiteral("Kombi"))->setGeometry(m_mw->x() + 700, m_mw->y() + 80,
                                                         320, 500);
        QVERIFY(legeInsFeld(feld, QStringLiteral("Rx")));
        QVERIFY(legeInsFeld(feld, QStringLiteral("BwFilter")));
        pruefeAppletHeraus(feld, QStringLiteral("Rx"), draussen(120, 200));
        pruefeAppletHeraus(feld, QStringLiteral("BwFilter"), draussen(150, 420));
    }

    // 3. Combined 2 genauso.
    void ausDemZweitenFeld()
    {
        KombiApplet* feld = m_mw->kombiFeldForTest(2);
        m_mw->appletVisibilityForTest()->ensureVisible(QStringLiteral("Kombi2"));
        raeumeAuf();
        QVERIFY(legeInsFeld(feld, QStringLiteral("PhoneCw")));
        pruefeAppletHeraus(feld, QStringLiteral("PhoneCw"), draussen(250, 250));
    }

    // 4. Rotor/Log ist kein Applet. Er bekommt sein Werkzeugfenster zurueck
    //    -- und das muss koennen, was es vorher konnte: hineingezogen werden
    //    und andocken.
    void rotorLogHerausUndWiederHinein()
    {
        KombiApplet* feld = m_mw->kombiFeldForTest(1);
        QVERIFY(m_mw->waehleKombiEintragForTest(feld, QStringLiteral("Rotor / Log")));
        raeumeAuf();
        QPointer<QWidget> panel;
        for (QWidget* w : feld->seiten()) {
            if (w->objectName() == QStringLiteral("RotorLog")) { panel = w; }
        }
        QVERIFY2(panel, "Voraussetzung: Rotor/Log liegt im Feld");
        m_mw->appletVisibilityForTest()->setVisible(QStringLiteral("WinRotorLog"), false);
        raeumeAuf();
        QVERIFY2(feld->seiten().contains(panel.data()),
                 "Voraussetzung: das Ausschalten laesst ihn im Feld");

        const QPoint wo = draussen(100, 180);
        QVERIFY(!KombiApplet::unter(wo));
        QPushButton* griff = pille(feld, QStringLiteral("Rotor / Log"));
        QVERIFY(griff);
        ziehe(griff, wo);

        QVERIFY(!feld->seiten().contains(panel.data()));
        ToolWindow* fenster = m_mw->rotorWindowForTest();
        QVERIFY2(fenster && fenster->isVisible(), "kein sichtbares Rotor/Log-Fenster");
        QCOMPARE(fenster->content(), panel.data());
        QVERIFY2(panel->isVisible(), "Rotor/Log-Fenster ohne Inhalt");
        QVERIFY2(fenster->geometry().contains(wo), "das Fenster steht woanders");
        QVERIFY(m_mw->appletVisibilityForTest()->isVisible(QStringLiteral("WinRotorLog")));

        // Wieder hinein: das Werkzeugfenster ueber dem Feld loslassen.
        const QPoint aufDemFeld = feld->mapToGlobal(QPoint(feld->width() / 2, 40));
        QCOMPARE(KombiApplet::unter(aufDemFeld), feld);
        emit fenster->abgelegtBei(aufDemFeld);
        raeumeAuf();
        QVERIFY2(feld->seiten().contains(panel.data()),
                 "das herausgezogene Rotor-Fenster laesst sich nicht mehr hineinziehen");

        // Noch einmal heraus, dann andocken.
        ziehe(pille(feld, QStringLiteral("Rotor / Log")), wo);
        fenster = m_mw->rotorWindowForTest();
        QVERIFY(fenster);
        emit fenster->dockRequested(fenster->id());
        raeumeAuf();
        QVERIFY2(!m_mw->rotorWindowForTest(),
                 "der Andock-Knopf des herausgezogenen Rotor-Fensters tut nichts");
        QVERIFY(panel);
    }

    // 5. „Remove" am Reiter laesst das Panel ohne Fenster verschwinden. Holt
    //    man es danach wieder, muss auch DIESES Fenster verdrahtet sein.
    void nachRemoveIstDasRotorFensterVerdrahtet()
    {
        KombiApplet* feld = m_mw->kombiFeldForTest(1);
        QVERIFY(m_mw->waehleKombiEintragForTest(feld, QStringLiteral("Rotor / Log")));
        raeumeAuf();
        QWidget* panel = nullptr;
        for (QWidget* w : feld->seiten()) {
            if (w->objectName() == QStringLiteral("RotorLog")) { panel = w; }
        }
        QVERIFY(panel);
        QVERIFY(m_mw->waehleReiterEintragForTest(feld, panel, QStringLiteral("Remove")));
        raeumeAuf();
        ToolWindow* fenster = m_mw->rotorWindowForTest();
        QVERIFY(fenster);
        QVERIFY2(!fenster->isVisible(), "Remove laesst nichts im Bild stehen");
        emit fenster->dockRequested(fenster->id());
        raeumeAuf();
        QVERIFY2(!m_mw->rotorWindowForTest(),
                 "der Andock-Knopf dieses Rotor-Fensters tut nichts");
    }

    // 6. Das dritte Gehaeuse: Combined als Seite im Seitenbereich. Dort
    //    gibt es keine Kopfzeile fuer Pillen -- ein sichtbarer Griff muss
    //    trotzdem da sein, und er muss herausfuehren.
    void ausDemSeitenbereich()
    {
        KombiApplet* feld = m_mw->kombiFeldForTest(2);
        QVERIFY(legeInsFeld(feld, QStringLiteral("PhoneCw"))
                || feld->seiten().size() > 0);
        m_mw->setSideAreaEnabledForTest(true);
        QVERIFY(m_mw->addToSideAreaForTest(QStringLiteral("Kombi2"), true));
        raeumeAuf();
        QTest::qWait(600);
        if (feld->seiten().isEmpty()) {
            QVERIFY(legeInsFeld(feld, QStringLiteral("PhoneCw")));
        }
        QVERIFY(legeInsFeld(feld, QStringLiteral("Eq")));
        QTest::qWait(300);

        AppletWidget* a = m_mw->appletForKeyForTest(QStringLiteral("Eq"));
        QPushButton* griff = nullptr;
        for (QPushButton* b : feld->window()->findChildren<QPushButton*>()) {
            if (b->text() == a->appletTitle() && b->isVisible()) { griff = b; }
        }
        QVERIFY2(griff, "im Seitenbereich ist kein Griff zu sehen");
        const QPoint wo = draussen(180, 350);
        ziehe(griff, wo);
        QVERIFY(!feld->seiten().contains(a));
        QVERIFY2(fensterVon(QStringLiteral("Eq")),
                 "aus dem Seitenbereich gezogen: kein sichtbares Fenster");
        QVERIFY(a->isVisible());
    }
};

QTEST_MAIN(TstRealKombiHerausziehen)
#include "tst_real_kombi_herausziehen.moc"
