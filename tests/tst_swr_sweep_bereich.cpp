// =================================================================
// tests/tst_swr_sweep_bereich.cpp  (Longpath)
// =================================================================
//
// Von/Bis im Sweep-Fenster (OE5SOS 2026-12-11: „ich moechte hier auch
// manuell eingeben, von wo bis wohin der sweep laeuft!"). Die Felder
// stehen beim Bandwechsel auf den Bandgrenzen, der Plan folgt ihnen und
// geht nie ueber das Band hinaus.
//
// Modification history (Longpath):
//   2026-12-11 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include <QtTest>
#include <QComboBox>
#include <QDoubleSpinBox>

#include "gui/widgets/SwrSweepPanel.h"

using namespace Longpath;

class TstSwrSweepBereich : public QObject
{
    Q_OBJECT
private slots:
    void felderFolgenDemBand();
    void planFolgtDenFeldern();
    void nieUeberDasBandHinaus();
};

static void waehle(QComboBox* c, Band b)
{
    const int i = c->findData(static_cast<int>(b));
    QVERIFY(i >= 0);
    c->setCurrentIndex(i);
}

void TstSwrSweepBereich::felderFolgenDemBand()
{
    SwrSweepPanel p;
    waehle(p.bandBoxForTest(), Band::Band40m);
    const SwrSweepPlan b = SwrSweepPlan::forBand(Band::Band40m);
    QCOMPARE(p.vonBoxForTest()->value(), b.startHz / 1e6);
    QCOMPARE(p.bisBoxForTest()->value(), b.stopHz / 1e6);
    QCOMPARE(p.vonBoxForTest()->minimum(), b.startHz / 1e6);
    QCOMPARE(p.bisBoxForTest()->maximum(), b.stopHz / 1e6);
}

void TstSwrSweepBereich::planFolgtDenFeldern()
{
    SwrSweepPanel p;
    waehle(p.bandBoxForTest(), Band::Band20m);
    p.vonBoxForTest()->setValue(14.100);
    p.bisBoxForTest()->setValue(14.250);
    const SwrSweepPlan plan = p.planAusFeldernForTest();
    QVERIFY(plan.isValid());
    QCOMPARE(plan.startHz, quint64(14100000));
    QCOMPARE(plan.stopHz,  quint64(14250000));
    QCOMPARE(plan.band, Band::Band20m);
    // Vertauscht: wird geordnet.
    p.vonBoxForTest()->setValue(14.300);
    p.bisBoxForTest()->setValue(14.200);
    const SwrSweepPlan v = p.planAusFeldernForTest();
    QCOMPARE(v.startHz, quint64(14200000));
    QCOMPARE(v.stopHz,  quint64(14300000));
    // Gleich: kein gueltiger Plan.
    p.bisBoxForTest()->setValue(14.300);
    QVERIFY(!p.planAusFeldernForTest().isValid());
}

void TstSwrSweepBereich::nieUeberDasBandHinaus()
{
    SwrSweepPanel p;
    waehle(p.bandBoxForTest(), Band::Band20m);
    p.vonBoxForTest()->setValue(1.0);     // Feld klemmt selbst
    p.bisBoxForTest()->setValue(30.0);
    const SwrSweepPlan b = SwrSweepPlan::forBand(Band::Band20m);
    const SwrSweepPlan plan = p.planAusFeldernForTest();
    QCOMPARE(plan.startHz, b.startHz);
    QCOMPARE(plan.stopHz,  b.stopHz);
    // Bandwechsel setzt zurueck.
    p.vonBoxForTest()->setValue(14.1);
    waehle(p.bandBoxForTest(), Band::Band40m);
    QCOMPARE(p.planAusFeldernForTest().startHz, SwrSweepPlan::forBand(Band::Band40m).startHz);
}

QTEST_MAIN(TstSwrSweepBereich)
#include "tst_swr_sweep_bereich.moc"
