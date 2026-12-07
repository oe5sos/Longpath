// SPDX-License-Identifier: GPL-3.0-or-later
// =================================================================
// tests/tst_ant1_sperre.cpp  (Longpath)
// =================================================================
//
// „ANT 1 darf nie auf 60, 80 und 160 m senden — das koennen nur die
// Drahtantennen." — Betreiber, 2026-12-03.
//
// Geprueft wird die Entscheidung selbst (`flexAntenneSperrtSenden`):
// welche Antenne auf welchem Band gesperrt ist und welche nicht. Der
// Eingriff in `flexTasten` / `flexAbstimmen` haengt an genau dieser
// Entscheidung.
// =================================================================

#include <QtTest/QtTest>

#include "core/AppSettings.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

using namespace Longpath;

class TstAnt1Sperre : public QObject
{
    Q_OBJECT

private:
    static SliceModel* eineScheibe(RadioModel& m)
    {
        m.addSlice();
        return m.activeSlice();
    }

    static bool sperrt(RadioModel& m, SliceModel* s, double mhz,
                       const QString& ant)
    {
        s->setFrequency(mhz * 1.0e6);
        s->setTxAntenna(ant);
        return m.flexAntenneSperrtSenden();
    }

private slots:
    void init()
    {
        RadioModel::setFlexAnt1SperrBaender({QStringLiteral("160m"),
                                             QStringLiteral("80m"),
                                             QStringLiteral("60m")});
    }

    void abWerkIstNichtsGesperrt()
    {
        auto& st = AppSettings::instance();
        st.remove(QStringLiteral("FlexAnt1TxLockBands"));
        st.setValue(QStringLiteral("StationCallsign"), QStringLiteral("DL1ABC"));
        RadioModel m;
        SliceModel* s = eineScheibe(m);
        QVERIFY(s);
        QVERIFY(!sperrt(m, s, 1.850, QStringLiteral("ANT1")));
        QVERIFY(!sperrt(m, s, 3.700, QStringLiteral("ANT1")));
    }

    void oe5sosHatDieSperreOhneZutun()
    {
        auto& st = AppSettings::instance();
        st.remove(QStringLiteral("FlexAnt1TxLockBands"));
        st.setValue(QStringLiteral("StationCallsign"), QStringLiteral("OE5SOS"));
        RadioModel m;
        SliceModel* s = eineScheibe(m);
        QVERIFY(s);
        QVERIFY(sperrt(m, s, 3.700, QStringLiteral("ANT1")));
    }

    void abgehaktIstFrei()
    {
        RadioModel::setFlexAnt1SperrBaender({});
        RadioModel m;
        SliceModel* s = eineScheibe(m);
        QVERIFY(s);
        QVERIFY(!sperrt(m, s, 3.700, QStringLiteral("ANT1")));
    }

    void ant1SperrtAufDenDrahtbaendern()
    {
        RadioModel m;
        SliceModel* s = eineScheibe(m);
        QVERIFY(s);
        QVERIFY2(sperrt(m, s, 1.850, QStringLiteral("ANT1")),  "160 m");
        QVERIFY2(sperrt(m, s, 3.700, QStringLiteral("ANT1")),  "80 m");
        QVERIFY2(sperrt(m, s, 5.357, QStringLiteral("ANT1")),  "60 m");
    }

    void ant1SperrtNichtAufDenAnderenBaendern()
    {
        RadioModel m;
        SliceModel* s = eineScheibe(m);
        QVERIFY(s);
        QVERIFY2(!sperrt(m, s, 7.100,  QStringLiteral("ANT1")), "40 m");
        QVERIFY2(!sperrt(m, s, 14.200, QStringLiteral("ANT1")), "20 m");
        QVERIFY2(!sperrt(m, s, 28.500, QStringLiteral("ANT1")), "10 m");
    }

    void andereAntennenSindNieGesperrt()
    {
        RadioModel m;
        SliceModel* s = eineScheibe(m);
        QVERIFY(s);
        QVERIFY2(!sperrt(m, s, 3.700, QStringLiteral("ANT2")), "ANT2 auf 80 m");
        QVERIFY2(!sperrt(m, s, 1.850, QStringLiteral("XVTA")), "XVTA auf 160 m");
    }

    void schreibweiseSpieltKeineRolle()
    {
        RadioModel m;
        SliceModel* s = eineScheibe(m);
        QVERIFY(s);
        QVERIFY(sperrt(m, s, 3.700, QStringLiteral("ant1")));
        QVERIFY(sperrt(m, s, 3.700, QStringLiteral(" ANT1 ")));
    }

    void ohneScheibeIstNichtsGesperrt()
    {
        RadioModel m;
        QVERIFY(!m.flexAntenneSperrtSenden());
    }
};

QTEST_MAIN(TstAnt1Sperre)
#include "tst_ant1_sperre.moc"
