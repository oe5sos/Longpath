// SPDX-License-Identifier: GPL-3.0-or-later
// =================================================================
// tests/tst_rollbereich_schwingt.cpp  (Longpath)
// =================================================================
// no-port-check: Longpath-original.
//
// 2026-12-12, Windows-Probebau 0.11.2: Absturz beim Start, 0xc00000fd
// (Stapelueberlauf). Im Speicherabzug: derselbe Zyklus 19718 Mal,
// QScrollArea::eventFilter -> updateScrollBars -> heightForWidth ->
// resize -> QResizeEvent -> QScrollArea::eventFilter, Breite fest 1210,
// Hoehe im Wechsel 1809 / 1765.
//
// Hier wird dieselbe Kette mit einem Inhalt nachgebaut, dessen
// Mindesthoehe bei gleicher Breite abwechselnd zwei Werte nennt.
// Der Inhalt hoert nach kGrenze Aufrufen von selbst auf zu schwingen,
// damit auch die GEGENPROBE (gewoehnlicher QScrollArea) nicht am
// Stapel stirbt, sondern nur zeigt, dass die Kette wirklich laeuft.
// =================================================================

#include <QtTest/QtTest>
#include <QScrollArea>
#include <QScrollBar>

#include "gui/widgets/GuardedScrollArea.h"

using namespace Longpath;

namespace {

// Ein Inhalt, dessen Mindesthoehe sich bei jeder Frage aendert, wie die
// des Rasters im Abzug (1809 <-> 1765 bei fester Breite). QScrollArea
// fragt sie in jeder Runde von updateScrollBars (qSmartMinSize) und
// stellt den Inhalt auf das Ergebnis -- das schickt ein QResizeEvent,
// das dieselbe Runde noch einmal startet.
class Schwinger : public QWidget
{
public:
    explicit Schwinger(int grenze) : m_grenze(grenze) {}

    QSize minimumSizeHint() const override
    {
        ++m_aufrufe;
        if (m_aufrufe > m_grenze) { return QSize(0, 1809); }   // ab hier ruhig
        // Die Antwort haengt von der Hoehe ab, die der Inhalt GERADE hat
        // (so wie FlowLayout::minimumSize von seiner letzten Geometrie):
        // steht er auf 1809, will er 1765, und umgekehrt. Nach Aufrufen
        // zu zaehlen ginge nicht -- Qt fragt zweimal je Runde, und der
        // Wechsel liefe im Gleichtakt an der benutzten Antwort vorbei.
        return QSize(0, height() == 1809 ? 1765 : 1809);       // 44 px Wechsel
    }

    int aufrufe() const { return m_aufrufe; }
    // Vor dem Zeigen sind die Resize-Ereignisse des Inhalts noch
    // aufgeschoben; die Schwingung beginnt erst, wenn er sichtbar ist.
    // Darum zaehlt der Pruefstand erst ab hier.
    void neuZaehlen() { m_aufrufe = 0; }

private:
    int m_grenze;
    mutable int m_aufrufe = 0;
};

// Ein gesunder Inhalt: gleiche Breite, gleiche Hoehe.
class Ruhig : public QWidget
{
public:
    Ruhig()
    {
        QSizePolicy sp(QSizePolicy::Preferred, QSizePolicy::Preferred);
        sp.setHeightForWidth(true);
        setSizePolicy(sp);
    }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int) const override { return 1800; }
};

}  // namespace

class TstRollbereichSchwingt : public QObject
{
    Q_OBJECT

private slots:
    // Gegenprobe: ohne Schutz laeuft die Kette tief. Ohne diesen Satz
    // wuesste man nicht, ob der Nachbau die Schleife ueberhaupt trifft.
    void gewoehnlicherRollbereichSchwingtTief()
    {
        QScrollArea flaeche;
        auto* inhalt = new Schwinger(400);
        flaeche.setWidgetResizable(true);
        flaeche.setWidget(inhalt);
        flaeche.resize(600, 400);
        flaeche.show();
        QTest::qWait(30);
        QVERIFY(inhalt->isVisible());
        inhalt->neuZaehlen();
        flaeche.resize(700, 500);        // jetzt rechnet der Rollbereich nach
        QTest::qWait(30);
        QVERIFY2(inhalt->aufrufe() >= 300,
                 qPrintable(QStringLiteral("Mindesthoehe nur %1 Mal gefragt - "
                                           "der Nachbau trifft die Schleife nicht")
                                .arg(inhalt->aufrufe())));
    }

    // Mit Schutz bleibt die Kette flach, und es steht im Zaehler.
    void geschuetzterRollbereichKappt()
    {
        GuardedScrollArea flaeche;
        auto* inhalt = new Schwinger(1500);   // ohne Schutz: ~3 MB Stapel
        flaeche.setWidgetResizable(true);
        flaeche.setWidget(inhalt);
        flaeche.resize(600, 400);
        flaeche.show();
        QTest::qWait(30);
        QVERIFY(inhalt->isVisible());
        inhalt->neuZaehlen();
        flaeche.resize(700, 500);        // jetzt rechnet der Rollbereich nach
        QTest::qWait(30);

        QVERIFY2(inhalt->aufrufe() < 100,
                 qPrintable(QStringLiteral("%1 Aufrufe - der Schutz greift nicht")
                                .arg(inhalt->aufrufe())));
        QVERIFY(flaeche.trips() >= 1);
        QVERIFY(flaeche.deepest() <= GuardedScrollArea::kMaxDepth);
        // Der Inhalt hat eine der beiden Hoehen, nicht irgendeine.
        QVERIFY2(inhalt->height() == 1809 || inhalt->height() == 1765,
                 qPrintable(QString::number(inhalt->height())));
        // Und der Rollbalken passt zur Hoehe, die steht.
        QCOMPARE(flaeche.verticalScrollBar()->maximum(),
                 inhalt->height() - flaeche.viewport()->height());
    }

    // Ein gesunder Inhalt merkt vom Schutz nichts: kein Kappen, flache
    // Tiefe, die Hoehe kommt wie bei QScrollArea.
    void gesunderInhaltBleibtUnberuehrt()
    {
        GuardedScrollArea flaeche;
        auto* inhalt = new Ruhig;
        flaeche.setWidgetResizable(true);
        flaeche.setWidget(inhalt);
        flaeche.resize(600, 400);
        flaeche.show();
        QTest::qWait(30);

        QCOMPARE(flaeche.trips(), 0);
        QVERIFY2(flaeche.deepest() <= 4,
                 qPrintable(QString::number(flaeche.deepest())));
        QCOMPARE(inhalt->height(), 1800);
        QCOMPARE(flaeche.verticalScrollBar()->maximum(),
                 1800 - flaeche.viewport()->height());

        // Fenster aendern: wieder ruhig.
        flaeche.resize(900, 500);
        QTest::qWait(30);
        QCOMPARE(flaeche.trips(), 0);
        QCOMPARE(inhalt->height(), 1800);
    }
};

QTEST_MAIN(TstRollbereichSchwingt)
#include "tst_rollbereich_schwingt.moc"
