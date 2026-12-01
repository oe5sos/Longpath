// tests/tst_schwebende_vollbildwechsel.cpp  (Longpath)
//
// Betreiber am 2026-12-01, mit zwei Bildern vom selben Stand: „wenn ich
// auf formatfüllend gehe verändern sich nciht alle fenster gleich". Im
// Vollbild war „Stehwelle" unten abgeschnitten, und zwischen ihm und
// „S-Meter" klaffte eine Luecke.
//
// Zwei Ursachen:
//  1. Die Leistenraender des NEUEN Zustands wurden auch vom ALTEN Rahmen
//     abgezogen. Im Vollbild faellt die Titelleiste weg (28 Punkte), der
//     obere Rand ist dort also ein anderer.
//  2. Jedes Fenster rastete nach dem Umrechnen fuer sich ins 16er-Raster:
//     zwei Fenster an derselben Linie landeten auf verschiedenen Linien.
//
// Die wegfallende Titelleiste gibt es offscreen nicht; hier steht an ihrer
// Stelle eine 28 Punkte hohe Werkzeugleiste, die mit dem Wechsel
// verschwindet und wiederkommt.
//
// Alte Fassung (404458e86): beide Faelle fallen um.
//
// Bewusst nicht abgeraeumt (wie tst_dock_ablage_nimmt_fenster_mit).
//
// =================================================================
// Modification history (Longpath):
//   2026-12-01 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt mit Anthropic Claude Code.
// =================================================================

// no-port-check: Longpath-original test file.

#include <QtTest>
#include <QScreen>
#include <QStringList>
#include <QToolBar>

#include "gui/MainWindow.h"
#include "gui/StyleConstants.h"
#include "gui/WindowPlacement.h"
#include "FensterFrist.h"

using namespace Longpath;

namespace {
// Ein schwebendes Fenster, wie Longpaths eigene: rahmenlos, Kind des
// Hauptfensters, rastet nach jeder Bewegung ins Raster ein.
class Schwebend : public QWidget
{
public:
    explicit Schwebend(QWidget* haupt)
        : QWidget(haupt, Qt::Tool | Qt::FramelessWindowHint)
    {
        setMinimumSize(48, 48);
    }

protected:
    void moveEvent(QMoveEvent* e) override
    {
        QWidget::moveEvent(e);
        snapToGridAfterSettle(this);
    }
    void resizeEvent(QResizeEvent* e) override
    {
        QWidget::resizeEvent(e);
        snapToGridAfterSettle(this);
    }
};

constexpr int kRaster = kSnapGridPx;
constexpr int kLuft = Style::kFensterLuftPx;
// Wie viele Punkte eine Linie neben ihrem Verhaeltnis liegen darf: eine
// halbe Rasterweite plus ein Punkt, oder eine ganze, wenn sie sonst aus
// der Arbeitsflaeche ragte.
constexpr int kLinieToleranz = kRaster;
constexpr int kTitelleiste = 28;

int aufRaster(int v) { return ((v + kRaster - 1) / kRaster) * kRaster; }
int unterRaster(int v) { return (v / kRaster) * kRaster; }
}  // namespace

class TestSchwebendeVollbildwechsel : public QObject
{
    Q_OBJECT

private:
    MainWindow* m_mw{nullptr};
    QToolBar* m_titel{nullptr};
    // Drei uebereinander (links), eines ueber die ganze Hoehe (rechts).
    QList<Schwebend*> m_stapel;
    Schwebend* m_hoch{nullptr};

    QRect arbeitsflaeche() const
    {
        return m_mw->frameGeometry().marginsRemoved(m_mw->leistenRaenderForTest());
    }

    void warte()
    {
        QTest::qWait(700);
        QTRY_VERIFY_WITH_TIMEOUT(m_mw->nachlaufRuhtForTest(), 5000);
        QTest::qWait(350);   // Raster-Nachhall der schwebenden Fenster
    }

    // Der Wechsel, wie ihn macOS bringt: die Titelleiste verschwindet (oder
    // kommt wieder) und das Hauptfenster nimmt eine andere Groesse an.
    void wechsle(bool vollbild, const QSize& groesse)
    {
        m_titel->setVisible(!vollbild);
        m_mw->resize(groesse);
        warte();
    }

    void stelle(Schwebend* w, int links, int oben, int rechts, int unten)
    {
        const EigeneBewegung wirSelbst;
        w->setGeometry(links, oben, rechts - kLuft - links, unten - kLuft - oben);
    }

    QList<Schwebend*> alle() const
    {
        QList<Schwebend*> l = m_stapel;
        l << m_hoch;
        return l;
    }

    QList<QRect> lagen() const
    {
        QList<QRect> l;
        for (Schwebend* w : alle()) { l << w->frameGeometry(); }
        return l;
    }

    static QString text(const QList<QRect>& l)
    {
        QStringList t;
        for (const QRect& r : l) {
            t << QStringLiteral("%1,%2 %3x%4").arg(r.x()).arg(r.y())
                     .arg(r.width()).arg(r.height());
        }
        return t.join(QStringLiteral(" | "));
    }

    // Die Ausgangslage: Linien auf dem Raster, in der Arbeitsflaeche.
    void stelleAusgangslage()
    {
        m_titel->setVisible(true);
        m_mw->resize(1104, 784);
        warte();
        const QRect a = arbeitsflaeche();
        const int oben  = aufRaster(a.top());
        const int unten = unterRaster(a.bottom() + 1 + kLuft);
        const int hoch  = unten - oben;
        const int m1 = oben + unterRaster(hoch / 2);
        const int m2 = m1 + unterRaster(hoch / 4);
        const int links = aufRaster(a.left());
        const int spalte = 256;
        stelle(m_stapel.at(0), links, oben, links + spalte, m1);
        stelle(m_stapel.at(1), links, m1, links + spalte, m2);
        stelle(m_stapel.at(2), links, m2, links + spalte, unten);
        const int r0 = links + spalte;
        stelle(m_hoch, r0, oben, r0 + spalte, unten);
        warte();
        m_mw->schwebendeMitziehenForTest();   // Basis = jetzt
        m_mw->vergissMitziehBasisForTest();
    }

private slots:

    void initTestCase()
    {
        m_mw = new MainWindow();
        m_titel = new QToolBar(m_mw);
        m_titel->setFixedHeight(kTitelleiste);
        m_titel->setMovable(false);
        m_mw->addToolBar(Qt::TopToolBarArea, m_titel);
        m_mw->resize(1104, 784);
        m_mw->show();
        QVERIFY2(QTest::qWaitForWindowExposed(m_mw, kFensterFrist),
                 "das Hauptfenster muss ueberhaupt erscheinen");
        QTest::qWait(300);
        const QRect schirm = m_mw->screen()->availableGeometry();
        QVERIFY2(schirm.width() >= 1600 && schirm.height() >= 1000,
                 "Pruefschirm zu klein");
        {
            const EigeneBewegung wirSelbst;
            m_mw->move(64, 64);
        }
        for (int i = 0; i < 3; ++i) { m_stapel << new Schwebend(m_mw); }
        m_hoch = new Schwebend(m_mw);
        for (Schwebend* w : alle()) { w->show(); }
        warte();

        // Die Werkzeugleiste muss den Rand wirklich verschieben.
        const int mit = m_mw->leistenRaenderForTest().top();
        m_titel->setVisible(false);
        QTest::qWait(200);
        const int ohne = m_mw->leistenRaenderForTest().top();
        m_titel->setVisible(true);
        QTest::qWait(200);
        QVERIFY2(mit - ohne >= kTitelleiste,
                 qPrintable(QStringLiteral("Rand mit %1, ohne %2").arg(mit).arg(ohne)));
    }

    // ── Fall 1: im Vollbild stehen alle im selben Verhaeltnis ────────────
    void vergroessertBleibenAlleImSelbenVerhaeltnis()
    {
        const QList<QSize> groessen{QSize(1440, 896), QSize(1392, 928),
                                    QSize(1520, 1008), QSize(1328, 864)};
        for (const QSize& g : groessen) {
            stelleAusgangslage();
            const QRect alt = arbeitsflaeche();
            const QList<QRect> vorher = lagen();

            wechsle(true, g);

            const QRect neu = arbeitsflaeche();
            const QList<QRect> nachher = lagen();
            const QString zeugen =
                QStringLiteral("%1x%2: Flaeche %3..%4 -> %5..%6; vorher %7; nachher %8")
                    .arg(g.width()).arg(g.height())
                    .arg(alt.top()).arg(alt.bottom())
                    .arg(neu.top()).arg(neu.bottom())
                    .arg(text(vorher), text(nachher));

            // Kein Spalt, kein Uebereinander im Stapel.
            for (int i = 0; i + 1 < m_stapel.size(); ++i) {
                const QRect o = nachher.at(i);
                const QRect u = nachher.at(i + 1);
                QVERIFY2(u.y() - (o.y() + o.height()) == kLuft, qPrintable(zeugen));
            }
            // Nebeneinander ebenso.
            QVERIFY2(nachher.at(3).x() - (nachher.at(0).x() + nachher.at(0).width())
                         == kLuft,
                     qPrintable(zeugen));
            // Gemeinsame Ober- und Unterkante bleiben gemeinsam.
            QVERIFY2(nachher.at(3).y() == nachher.at(0).y(), qPrintable(zeugen));
            QVERIFY2(nachher.at(3).bottom() == nachher.at(2).bottom(),
                     qPrintable(zeugen));
            // Jede Linie dort, wo das Verhaeltnis sie hinlegt, und keine
            // ausserhalb der Arbeitsflaeche.
            const double fy = double(neu.height()) / double(alt.height());
            for (int i = 0; i < vorher.size(); ++i) {
                const int lv[2] = {vorher.at(i).y(),
                                   vorher.at(i).y() + vorher.at(i).height() + kLuft};
                const int ln[2] = {nachher.at(i).y(),
                                   nachher.at(i).y() + nachher.at(i).height() + kLuft};
                for (int k = 0; k < 2; ++k) {
                    const double soll = neu.y() + (lv[k] - alt.y()) * fy;
                    QVERIFY2(qAbs(ln[k] - soll) <= kLinieToleranz, qPrintable(zeugen));
                }
                QVERIFY2(ln[0] >= neu.y(), qPrintable(zeugen));
                QVERIFY2(ln[1] <= neu.bottom() + 1 + kLuft, qPrintable(zeugen));
            }
        }
    }

    // ── Fall 1a: der freie Platz hinkt dem Vollbild hinterher ────────────
    // 2026-12-01, zweiter Befund am Geraet: das S-Meter sass formatfuellend
    // eine Titelleistenhoehe zu hoch unter „Combined 2". Der Schirm meldet
    // beim Wechsel noch die Flaeche ueber dem Dock (bis 882 statt 956);
    // darauf begrenzt, rutschte das unterste Feld nach oben.
    void dockPlatzSchiebtDasUntersteFeldNichtHinauf()
    {
        stelleAusgangslage();
        // Am Geraet: Flaeche bis 835, freier Platz bis 882, im Vollbild
        // Flaeche bis 909.
        const int dock = arbeitsflaeche().bottom() + 48;
        m_mw->setFreierPlatzForTest(QRect(0, 0, 1920, dock));

        wechsle(true, QSize(1440, 896));

        const QRect neu = arbeitsflaeche();
        const QList<QRect> n = lagen();
        const QString zeugen =
            QStringLiteral("Flaeche %1..%2; %3").arg(neu.top()).arg(neu.bottom())
                .arg(text(n));
        qInfo().noquote() << "Platz bis" << dock << zeugen;
        QVERIFY2(neu.bottom() > dock + kRaster, "das Vollbild muss tiefer reichen");
        m_mw->setFreierPlatzForTest(QRect());
        for (int i = 0; i + 1 < m_stapel.size(); ++i) {
            QVERIFY2(n.at(i + 1).y() - (n.at(i).y() + n.at(i).height()) == kLuft,
                     qPrintable(zeugen));
        }
        QVERIFY2(n.at(3).y() == n.at(0).y(), qPrintable(zeugen));
        QVERIFY2(n.at(3).bottom() == n.at(2).bottom(), qPrintable(zeugen));
        QVERIFY2(neu.bottom() + 1 - (n.at(2).bottom() + 1) <= kLinieToleranz,
                 qPrintable(zeugen));
    }

    // ── Fall 1b: eine Leiste aendert sich OHNE Groessenwechsel ───────────
    // (die Befehlsleiste mit einer Reihe mehr oder weniger). Danach muss
    // vom neuen Rand aus gerechnet werden, nicht vom gemerkten alten.
    void leisteOhneGroessenwechselWirdNachgefuehrt()
    {
        stelleAusgangslage();
        m_titel->setVisible(false);
        warte();
        const QRect alt = arbeitsflaeche();
        const QList<QRect> vorher = lagen();

        m_mw->resize(1440, 896);
        warte();

        const QRect neu = arbeitsflaeche();
        const QList<QRect> nachher = lagen();
        const double fy = double(neu.height()) / double(alt.height());
        for (int i = 0; i < vorher.size(); ++i) {
            const double soll = neu.y() + (vorher.at(i).y() - alt.y()) * fy;
            QVERIFY2(qAbs(nachher.at(i).y() - soll) <= kLinieToleranz,
                     qPrintable(QStringLiteral("Fenster %1: soll %2; %3")
                                    .arg(i).arg(soll).arg(text(nachher))));
        }
        m_titel->setVisible(true);
        warte();
    }

    // ── Fall 1c: beim Start kommt die Titelleiste erst nach dem Profil ───
    // 2026-12-01, dritter Befund am Geraet: im Vollbild gesichert, normal
    // gestartet -- das Profil wurde umgerechnet, bevor die Titelleiste
    // vermessen war (oberer Rand 91 statt 123). Panadapter und „Combined"
    // lagen danach auf der Befehlsleiste.
    void spaeteTitelleisteBeimStartWirdNachgerechnet()
    {
        stelleAusgangslage();
        // Der Stand im Profil: gross, ohne Titelleiste.
        wechsle(true, QSize(1440, 896));
        const QRect profilRahmen = m_mw->frameGeometry();
        const QMargins profilLeisten = m_mw->leistenRaenderForTest();
        const QRect alt = arbeitsflaeche();
        const QList<QRect> gesichert = lagen();

        // „Start": klein, noch ohne Titelleiste; das Profil stellt die
        // gesicherten Punkte und rechnet um.
        {
            const EigeneBewegung wirSelbst;
            m_mw->resize(1104, 784);
        }
        warte();
        {
            const EigeneBewegung wirSelbst;
            for (int i = 0; i < alle().size(); ++i) {
                alle().at(i)->setGeometry(gesichert.at(i));
            }
        }
        QTest::qWait(350);
        m_mw->vergissMitziehBasisForTest();
        m_mw->setProfilRahmenForTest(profilRahmen, profilLeisten);
        QVERIFY(m_mw->schwebendeNachProfilrahmenForTest());
        QTest::qWait(500);

        // Jetzt erst kommt die Titelleiste.
        m_titel->setVisible(true);
        warte();

        const QRect neu = arbeitsflaeche();
        const QList<QRect> n = lagen();
        const QString zeugen =
            QStringLiteral("Flaeche %1..%2 -> %3..%4; Profil %5; jetzt %6")
                .arg(alt.top()).arg(alt.bottom()).arg(neu.top()).arg(neu.bottom())
                .arg(text(gesichert), text(n));
        const double fy = double(neu.height()) / double(alt.height());
        for (int i = 0; i < n.size(); ++i) {
            QVERIFY2(n.at(i).y() >= neu.y(), qPrintable(zeugen));
            const double soll = neu.y() + (gesichert.at(i).y() - alt.y()) * fy;
            QVERIFY2(qAbs(n.at(i).y() - soll) <= kLinieToleranz, qPrintable(zeugen));
        }
        QVERIFY2(n.at(3).y() == n.at(0).y(), qPrintable(zeugen));
        QVERIFY2(n.at(3).bottom() == n.at(2).bottom(), qPrintable(zeugen));
        for (int i = 0; i + 1 < m_stapel.size(); ++i) {
            QVERIFY2(n.at(i + 1).y() - (n.at(i).y() + n.at(i).height()) == kLuft,
                     qPrintable(zeugen));
        }
    }

    // ── Fall 2: hin und zurueck, mehrfach, ohne Wandern ──────────────────
    void mehrfachHinUndZurueckWandertNichts()
    {
        stelleAusgangslage();
        const QSize klein = m_mw->size();
        const QList<QRect> vorher = lagen();
        QList<QRect> voll;
        for (int runde = 0; runde < 4; ++runde) {
            wechsle(true, QSize(1440, 896));
            if (runde == 0) { voll = lagen(); }
            QVERIFY2(lagen() == voll,
                     qPrintable(QStringLiteral("Runde %1 gross: %2 -- erste: %3")
                                    .arg(runde).arg(text(lagen()), text(voll))));
            wechsle(false, klein);
            QVERIFY2(lagen() == vorher,
                     qPrintable(QStringLiteral("Runde %1 klein: %2 -- vorher: %3")
                                    .arg(runde).arg(text(lagen()), text(vorher))));
        }
    }
};

QTEST_MAIN(TestSchwebendeVollbildwechsel)
#include "tst_schwebende_vollbildwechsel.moc"
