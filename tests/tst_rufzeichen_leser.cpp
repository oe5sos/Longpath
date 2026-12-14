// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath-original (2026-12-02). Der Rufzeichenleser der Mitschrift
// (src/asr/RufzeichenLeser) gegen das Original, aus dem er portiert ist.
//
// Die Erwartungswerte in den Tabellen `kSaetze` und `kLaeufe` sind NICHT
// von Hand geschrieben: sie sind die Ausgabe von SparkGaps eigenem
// voice/voice_spot.py [@561e1373e] (tokens/calls_in, runner_hits mit
// STRICT, asks_for_call, copies_needed) auf denselben Saetzen, am
// 2026-12-02 mit python3 erzeugt. Faellt ein Fall, weicht der Port vom
// Original ab — oder das Original hat sich geaendert und die Tabelle
// gehoert neu erzeugt.
//
// Die Faelle darunter (Rollen, Meldungen, MASTER.SCP) pruefen, was
// Longpath dazugebaut hat.
//
// Modification history (Longpath):
//   2026-12-02 — Angelegt fuer Longpath von Martin Fischer,
//                KI-gestuetzt ueber Anthropic Claude.

#include <QtTest>

#include <QTemporaryDir>

#include <cmath>

#include "asr/RufzeichenLeser.h"

using namespace Longpath;
using namespace Longpath::RufzeichenLeser;

namespace {

struct Satz {
    QString text;
    QString erwartet;   // "CALL@erstes-letztes" je Fund, mit Leerzeichen getrennt
};

struct Durchgang {
    double  t;
    QString text;
    double  logprob;
};

struct Lauf {
    QString name;
    QVector<Durchgang> durchgaenge;
    QString erwartet;   // "zeit:CALL" je Rufer-Lesung, mit Leerzeichen getrennt
};

QString alsText(const QVector<Fund>& funde)
{
    QStringList teile;
    for (const Fund& f : funde) {
        teile << QStringLiteral("%1@%2-%3").arg(f.call).arg(f.first).arg(f.last);
    }
    return teile.join(QLatin1Char(' '));
}

// Ausgabe von voice_spot.py calls_in(tokens(text)) [@561e1373e]
const QVector<Satz> kSaetze{
    {QStringLiteral("CQ contest, CQ contest, Whiskey Foxtrot 8 Zulu, contest"),
     QStringLiteral("WF8Z@4-7")},
    {QStringLiteral("Kilo Foxtrot for India"),
     QStringLiteral("KF4I@0-3")},
    {QStringLiteral("Whiskey Fox 8 Zulu"),
     QStringLiteral("WF8Z@0-3")},
    {QStringLiteral("Papa 40 Whiskey"),
     QStringLiteral("P40W@0-2")},
    {QStringLiteral("CQ contest Papa Forty Whiskey"),
     QStringLiteral("P40W@2-4")},
    {QStringLiteral("CQ20, CQ20, November 2 Alpha India Charlie"),
     QStringLiteral("N2AIC@4-8")},
    {QStringLiteral("CQ Japan, Kilo One Alpha Bravo Charlie"),
     QStringLiteral("K1ABC@2-6")},
    {QStringLiteral("CQ contest, Japan 62 Kilo"),
     QStringLiteral("J62K@2-4")},
    {QStringLiteral("Oscar Echo 5 Sierra Oscar Sierra portable six"),
     QStringLiteral("OE5SOS/6@0-5")},
    {QStringLiteral("This is Oscar Echo Five Sierra Oscar Sierra, QRZ?"),
     QStringLiteral("OE5SOS@2-7")},
    {QStringLiteral("K3NM, you're 59 05"),
     QStringLiteral("K3NM@0-0")},
    {QStringLiteral("Kilo 3 November Mike, 59 05"),
     QStringLiteral("K3NM@0-3")},
    {QStringLiteral("Thank you, Delta Lima 1 Alpha Bravo Charlie, 73"),
     QStringLiteral("DL1ABC@2-7")},
    {QStringLiteral("Thanks, WF8Z, contest"),
     QStringLiteral("WF8Z@1-1")},
    {QStringLiteral("AA3B AA3B"),
     QStringLiteral("AA3B@0-0 AA3B@1-1")},
    {QStringLiteral("Alpha Alpha 3 Bravo, Alpha Alpha 3 Kilo"),
     QStringLiteral("AA3B@0-3 AA3B@4-7")},
    {QStringLiteral("KF4I, CE"),
     QStringLiteral("")},
    {QStringLiteral("Hotel Bravo 9 Bravo Ocean X-ray"),
     QStringLiteral("")},
    {QStringLiteral("Delta Lima One Alpha Bravo Charlie"),
     QStringLiteral("DL1ABC@0-5")},
    {QStringLiteral("CQ CQ CQ de Oscar Echo 5 Sierra Oscar Sierra, Oscar Echo 5 Sierra Oscar Sierra, standing by"),
     QStringLiteral("OE5SOS@4-9 OE5SOS@10-15")},
    {QStringLiteral("seek you contest India Kilo 2 Alfa Bravo Charlie"),
     QStringLiteral("IK2ABC@2-7")},
    {QStringLiteral("CQ DX CQ DX this is Juliet Alpha 1 November Foxtrot Delta"),
     QStringLiteral("JA1NFD@6-11")},
    {QStringLiteral("Italy Kilowatt 4 Sugar Radio Germany"),
     QStringLiteral("")},
    {QStringLiteral("Roger roger, 59 14, thank you"),
     QStringLiteral("")},
    {QStringLiteral("QRZ, Echo Alpha 8 Radio Mexico"),
     QStringLiteral("EA8RM@1-5")},
    {QStringLiteral("number 40, 599"),
     QStringLiteral("")},
    {QStringLiteral("C Q contest, Germany, Delta Kilo 7 Zulu Tango"),
     QStringLiteral("DK7ZT@3-7")},
    {QStringLiteral("Sierra 5 3 Mike contest"),
     QStringLiteral("S53M@0-3")},
    {QStringLiteral("9 Alpha 1 Alpha, CQ contest"),
     QStringLiteral("9A1A@0-3")},
    {QStringLiteral("Four X-ray 1 Golf Echo calling CQ"),
     QStringLiteral("4X1GE@0-4")},
};

// Ausgabe von voice_spot.py runner_hits(segs), STRICT [@561e1373e]
const QVector<Lauf> kLaeufe{
    {QStringLiteral("wf8z"),
        {{0, QStringLiteral("CQ contest, CQ contest, Whiskey Foxtrot 8 Zulu, contest"), -0.2},
         {10, QStringLiteral("Kilo 3 November Mike, you're 59 05"), -0.2},
         {20, QStringLiteral("Thanks, WF8Z, contest"), -0.2},
         {50, QStringLiteral("Delta Lima 1 Alpha Bravo Charlie"), -0.2}},
        QStringLiteral("0:WF8Z 20:WF8Z")},
    {QStringLiteral("frage"),
        {{0, QStringLiteral("CQ contest Oscar Echo 5 Sierra Oscar Sierra, QRZ"), -0.2},
         {5, QStringLiteral("Again?"), -0.2},
         {8, QStringLiteral("CQ contest Delta Lima 1 Alpha Bravo Charlie"), -0.2},
         {12, QStringLiteral("CQ contest Oscar Echo 5 Sierra Oscar Sierra"), -0.2}},
        QStringLiteral("0:OE5SOS 12:OE5SOS")},
    {QStringLiteral("zweifel"),
        {{0, QStringLiteral("CQ contest Whiskey Foxtrot 8 Zulu"), -0.9},
         {5, QStringLiteral("CQ contest Whiskey Foxtrot 8 Zulu"), -0.3}},
        QStringLiteral("5:WF8Z")},
    {QStringLiteral("ohnecq"),
        {{0, QStringLiteral("This is Oscar Echo 5 Sierra Oscar Sierra"), -0.2},
         {100, QStringLiteral("This is Oscar Echo 5 Sierra Oscar Sierra"), -0.2}},
        QStringLiteral("")},
    {QStringLiteral("doppelt"),
        {{0, QStringLiteral("CQ CQ AA3B AA3B contest"), -0.2}},
        QStringLiteral("0:AA3B 0:AA3B")},
    {QStringLiteral("selfid"),
        {{0, QStringLiteral("CQ CQ CQ"), -0.2},
         {10, QStringLiteral("this is Oscar Echo 5 Sierra Oscar Sierra"), -0.2},
         {45, QStringLiteral("this is Oscar Echo 5 Sierra Oscar Sierra"), -0.2}},
        QStringLiteral("10:OE5SOS")},
};

}  // namespace

class TestRufzeichenLeser : public QObject
{
    Q_OBJECT

private slots:
    // ─── Der Port gegen das Original ────────────────────────────────

    void dieRufzeichenStimmenMitDemOriginal()
    {
        for (const Satz& s : kSaetze) {
            const QString ist = alsText(callsIn(tokens(s.text)));
            QVERIFY2(ist == s.erwartet,
                     qPrintable(QStringLiteral("\"%1\": ist [%2], Original [%3]")
                                    .arg(s.text, ist, s.erwartet)));
        }
        QVERIFY(kSaetze.size() >= 30);
    }

    void dieRuferLesungenStimmenMitDemOriginal()
    {
        for (const Lauf& l : kLaeufe) {
            Mitschrift m;
            QStringList ist;
            for (const Durchgang& d : l.durchgaenge) {
                const auto erg = m.feed(d.t, d.text, static_cast<float>(std::exp(d.logprob)),
                                        14200.0);
                for (const auto& g : erg.gehoert) {
                    if (g.cqRufer) {
                        ist << QStringLiteral("%1:%2").arg(static_cast<int>(d.t)).arg(g.call);
                    }
                }
            }
            QVERIFY2(ist.join(QLatin1Char(' ')) == l.erwartet,
                     qPrintable(QStringLiteral("Lauf %1: ist [%2], Original [%3]")
                                    .arg(l.name, ist.join(QLatin1Char(' ')), l.erwartet)));
        }
    }

    void dieRueckfrageWirdWieImOriginalErkannt()
    {
        QCOMPARE(asksForCall(QStringLiteral("Again?")), true);
        QCOMPARE(asksForCall(QStringLiteral("your call?")), true);
        QCOMPARE(asksForCall(QStringLiteral("What's your call")), true);
        QCOMPARE(asksForCall(QStringLiteral("say again")), true);
        QCOMPARE(asksForCall(QStringLiteral("CQ contest")), false);
        QCOMPARE(asksForCall(QStringLiteral("call sign please?")), false);
        QCOMPARE(asksForCall(QStringLiteral("once again thank you")), false);
    }

    void dieNoetigenLesungenStimmenMitDemOriginal()
    {
        // Ohne MASTER.SCP: jedes Nicht-US-Rufzeichen wartet auf die dritte.
        Mitschrift leer;
        QCOMPARE(leer.lesungenNoetig(QStringLiteral("WF8Z")), 2);
        QCOMPARE(leer.lesungenNoetig(QStringLiteral("OE5SOS")), 3);
        QCOMPARE(leer.lesungenNoetig(QStringLiteral("KC5SCKK")), 3);
        QCOMPARE(leer.lesungenNoetig(QStringLiteral("DL1ABC")), 3);
        QCOMPARE(leer.lesungenNoetig(QStringLiteral("AA3B")), 2);
        QCOMPARE(leer.lesungenNoetig(QStringLiteral("9A1A")), 3);
        QCOMPARE(leer.lesungenNoetig(QStringLiteral("W1AW")), 2);

        Mitschrift mitListe;
        mitListe.setBekannte({QStringLiteral("OE5SOS"), QStringLiteral("DL1ABC")});
        QCOMPARE(mitListe.lesungenNoetig(QStringLiteral("WF8Z")), 2);
        QCOMPARE(mitListe.lesungenNoetig(QStringLiteral("OE5SOS")), 2);
        QCOMPARE(mitListe.lesungenNoetig(QStringLiteral("KC5SCKK")), 3);
        QCOMPARE(mitListe.lesungenNoetig(QStringLiteral("DL1ABC")), 2);
        QCOMPARE(mitListe.lesungenNoetig(QStringLiteral("9A1A")), 3);
    }

    // ─── Was Longpath dazugebaut hat ────────────────────────────────

    void derRuferWirdNachZweiLesungenGenauEinmalGemeldet()
    {
        Mitschrift m;
        const QString cq = QStringLiteral("CQ contest, Whiskey Foxtrot 8 Zulu, contest");
        auto a = m.feed(0.0, cq, 0.9f, 14200.0);
        QVERIFY(a.spots.isEmpty());                       // eine Lesung ist keine
        QCOMPARE(a.gehoert.size(), 1);
        QVERIFY(a.gehoert.first().cqRufer);
        QCOMPARE(a.gehoert.first().lesungen, 1);

        auto b = m.feed(20.0, cq, 0.9f, 14200.0);
        QCOMPARE(b.spots, QStringList{QStringLiteral("WF8Z")});
        QCOMPARE(b.gehoert.first().lesungen, 2);

        auto c = m.feed(40.0, cq, 0.9f, 14200.0);
        QVERIFY(c.spots.isEmpty());                       // nicht bei jeder Lesung neu
    }

    void einUnbekanntesRufzeichenBrauchtDrei_einBekanntesZwei()
    {
        const QString cq = QStringLiteral("CQ contest Oscar Echo 5 Sierra Oscar Sierra");
        Mitschrift ohne;
        QVERIFY(ohne.feed(0.0, cq, 0.9f, 7100.0).spots.isEmpty());
        QVERIFY(ohne.feed(10.0, cq, 0.9f, 7100.0).spots.isEmpty());
        QCOMPARE(ohne.feed(20.0, cq, 0.9f, 7100.0).spots, QStringList{QStringLiteral("OE5SOS")});

        Mitschrift mit;
        mit.setBekannte({QStringLiteral("OE5SOS")});
        QVERIFY(mit.feed(0.0, cq, 0.9f, 7100.0).spots.isEmpty());
        const auto zweite = mit.feed(10.0, cq, 0.9f, 7100.0);
        QCOMPARE(zweite.spots, QStringList{QStringLiteral("OE5SOS")});
        QVERIFY(zweite.gehoert.first().bekannt);
    }

    void derAnruferStehtInDerListeUndWirdNieGemeldet()
    {
        // Wer selbst CQ ruft, will die Anrufer lesen: sie stehen in
        // `gehoert`, zaehlen aber nie als Rufer.
        Mitschrift m;
        m.feed(0.0, QStringLiteral("CQ contest, Whiskey Foxtrot 8 Zulu, contest"), 0.9f, 14200.0);
        for (int i = 0; i < 4; ++i) {
            const auto e = m.feed(10.0 + i, QStringLiteral("Kilo 3 November Mike, you're 59 05"),
                                  0.9f, 14200.0);
            QCOMPARE(e.gehoert.size(), 1);
            QCOMPARE(e.gehoert.first().call, QStringLiteral("K3NM"));
            QVERIFY(e.gehoert.first().anrufer);
            QVERIFY(!e.gehoert.first().cqRufer);
            QVERIFY(e.spots.isEmpty());
        }
    }

    void dieAntwortAufEineRueckfrageIstEinAnrufer()
    {
        Mitschrift m;
        m.feed(0.0, QStringLiteral("CQ contest Oscar Echo 5 Sierra Oscar Sierra, QRZ"), 0.9f, 7100.0);
        m.feed(5.0, QStringLiteral("Again?"), 0.9f, 7100.0);
        const auto e = m.feed(8.0, QStringLiteral("CQ contest Delta Lima 1 Alpha Bravo Charlie"),
                              0.9f, 7100.0);
        QCOMPARE(e.gehoert.size(), 1);
        QCOMPARE(e.gehoert.first().call, QStringLiteral("DL1ABC"));
        QVERIFY(e.gehoert.first().anrufer);
        QVERIFY(!e.gehoert.first().cqRufer);
    }

    void einDurchgangAnDemDerErkennerZweifeltWirdVerworfen()
    {
        Mitschrift m;
        // exp(-0.9) = 0,407 liegt unter der Schranke exp(-0.8) = 0,449.
        const auto e = m.feed(0.0, QStringLiteral("CQ contest Whiskey Foxtrot 8 Zulu"), 0.40f,
                              14200.0);
        QVERIFY(e.verworfen);
        QVERIFY(e.gehoert.isEmpty());
        QVERIFY(m.feed(1.0, QStringLiteral("x"), 0.0f, 14200.0).verworfen);   // 0 ist kein Logarithmus
    }

    void eineAndereFrequenzZaehltNichtMit()
    {
        Mitschrift m;
        const QString cq = QStringLiteral("CQ contest, Whiskey Foxtrot 8 Zulu, contest");
        m.feed(0.0, cq, 0.9f, 14200.0);
        // 2 kHz daneben: eine eigene Zaehlung (POOL_KHZ = 0,5).
        QVERIFY(m.feed(10.0, cq, 0.9f, 14202.0).spots.isEmpty());
        QCOMPARE(m.feed(20.0, cq, 0.9f, 14202.3).spots, QStringList{QStringLiteral("WF8Z")});
    }

    void nachZehnMinutenStilleBeginntDieZaehlungNeu()
    {
        Mitschrift m;
        const QString cq = QStringLiteral("CQ contest, Whiskey Foxtrot 8 Zulu, contest");
        m.feed(0.0, cq, 0.9f, 14200.0);
        QVERIFY(m.feed(700.0, cq, 0.9f, 14200.0).spots.isEmpty());   // > POOL_S
        QCOMPARE(m.feed(710.0, cq, 0.9f, 14200.0).spots, QStringList{QStringLiteral("WF8Z")});
    }

    void resetVergisstAlles()
    {
        Mitschrift m;
        const QString cq = QStringLiteral("CQ contest, Whiskey Foxtrot 8 Zulu, contest");
        m.feed(0.0, cq, 0.9f, 14200.0);
        m.reset();
        QVERIFY(m.feed(5.0, cq, 0.9f, 14200.0).spots.isEmpty());
    }

    void dieMasterScpWirdGelesen()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString pfad = dir.filePath(QStringLiteral("MASTER.SCP"));
        QFile f(pfad);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("# VER20261111\n! Kommentar\nOE5SOS\n  dl1abc  \n\nWF8Z\n");
        f.close();

        const QSet<QString> calls = ladeScp(pfad);
        QCOMPARE(calls.size(), 3);
        QVERIFY(calls.contains(QStringLiteral("OE5SOS")));
        QVERIFY(calls.contains(QStringLiteral("DL1ABC")));
        QVERIFY(ladeScp(dir.filePath(QStringLiteral("gibt-es-nicht"))).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestRufzeichenLeser)
#include "tst_rufzeichen_leser.moc"
