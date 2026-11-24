// no-port-check: Longpath-original test for the hard transmit-drive ceiling
// (2026-11-23).
//
// Hintergrund: Der Betreiber sah bei FT8 auf der Anvelina mit wenigen Watt
// am Regler sofort ueber 200 W in der Anzeige. Die Grenze in
// core/safety/TxDriveCeiling.h sitzt an der letzten Stelle vor dem Draht
// und gilt fuer jeden Sendeweg. Dieser Test prueft die Rechnung der Grenze
// und dass sie sich nicht von selbst aufweicht.
//
// Gegenprobe: ersetzt man in begrenzeSendeantrieb den Schnitt durch
// `return level;`, schlagen schnittAufDieVorgabe und
// nullIstNull-Null-Faelle nicht an -- schnittAufDieVorgabe faellt.

#include <QtTest/QtTest>

#include "core/safety/TxDriveCeiling.h"
#include "core/HpsdrModel.h"
#include "models/RadioModel.h"

using namespace Longpath;

class TestTxDriveCeiling : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        safety::setzeSendeantriebDeckeProzent(
            safety::kSendeantriebDeckeProzentVorgabe);
    }

    void dieVorgabeIstKlein()
    {
        // 15 Prozent von 255, abgerundet.
        QCOMPARE(safety::kSendeantriebDeckeProzentVorgabe, 15);
        QCOMPARE(safety::sendeantriebDecke(), 38);
    }

    void schnittAufDieVorgabe()
    {
        // Voller Pegel, der alles andere uebertraegt, wird geschnitten.
        QCOMPARE(safety::begrenzeSendeantrieb(255), 38);
        QCOMPARE(safety::begrenzeSendeantrieb(200), 38);
        QCOMPARE(safety::begrenzeSendeantrieb(39), 38);
    }

    void daruntereBleibtUnveraendert()
    {
        QCOMPARE(safety::begrenzeSendeantrieb(0), 0);
        QCOMPARE(safety::begrenzeSendeantrieb(12), 12);
        QCOMPARE(safety::begrenzeSendeantrieb(38), 38);
    }

    void ungueltigeWerteBleibenImBereich()
    {
        QCOMPARE(safety::begrenzeSendeantrieb(-5), 0);
        QCOMPARE(safety::begrenzeSendeantrieb(100000), 38);
    }

    void dieGrenzeLaesstSichNurMitAbsichtAnheben()
    {
        safety::setzeSendeantriebDeckeProzent(40);
        QCOMPARE(safety::sendeantriebDecke(), 102);
        QCOMPARE(safety::begrenzeSendeantrieb(255), 102);

        // Mehr als 100 Prozent gibt es nicht.
        safety::setzeSendeantriebDeckeProzent(1000);
        QCOMPARE(safety::sendeantriebDeckeProzent(), 100);
        QCOMPARE(safety::begrenzeSendeantrieb(255), 255);

        // Negativ wird zu null: dann geht gar nichts hinaus.
        safety::setzeSendeantriebDeckeProzent(-3);
        QCOMPARE(safety::sendeantriebDeckeProzent(), 0);
        QCOMPARE(safety::begrenzeSendeantrieb(255), 0);
    }

    // Das allgemeine Orion MkII hat eine ungeeichte PA-Tabelle (Platzhalter
    // 100). Dort gilt hoechstens 5 Prozent, beim Anvelina-Modell die 15.
    void ungeeichtesModellSenktDieGrenze()
    {
        RadioModel radio;
        radio.setHpsdrModelForTest(HPSDRModel::ORIONMKII);
        QCOMPARE(safety::sendeantriebDeckeProzent(), 5);
        QCOMPARE(safety::sendeantriebDecke(), 12);
        QCOMPARE(safety::begrenzeSendeantrieb(255), 12);

        radio.setHpsdrModelForTest(HPSDRModel::ANVELINAPRO3);
        QCOMPARE(safety::sendeantriebDeckeProzent(),
                 safety::kSendeantriebDeckeProzentVorgabe);

        // Zurueck auf Orion MkII: wieder 5.
        radio.setHpsdrModelForTest(HPSDRModel::ORIONMKII);
        QCOMPARE(safety::sendeantriebDeckeProzent(), 5);
    }

    void nullProzentSperrtAlles()
    {
        safety::setzeSendeantriebDeckeProzent(0);
        QCOMPARE(safety::begrenzeSendeantrieb(1), 0);
        QCOMPARE(safety::begrenzeSendeantrieb(255), 0);
    }
};

QTEST_GUILESS_MAIN(TestTxDriveCeiling)
#include "tst_tx_drive_ceiling.moc"
