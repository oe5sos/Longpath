// no-port-check: Longpath-original test, no Thetis logic.
//
// ── Panadapter beim Senden: das Empfangsbild bleibt stehen (2026-11-20) ─
//
// Betreiber an der FLEX-8400 bei FT8: „wenn ich sende ist alles orange und
// keine peaks ersichtlich", „beim emfang in gruen viel besser". Gewaehlt:
// Entwurf 1 „wie Empfang" (werkzeug/entwuerfe-pan-beim-senden-2026-11-20).
//
// Dieser Pruefstand nagelt fest:
//   1. ab Werk Bild live (Halten aus), Wahl ueberlebt den Neustart;
//   2. beim Senden bleibt die Spur neben der TX-Box das letzte
//      Empfangsbild, in der Box laeuft sie live (2026-11-28); danach
//      noch 400 ms das reine Empfangsbild, dann laeuft sie wieder;
//   3. (Weg 1, 2026-11-28) der Wasserfall laeuft beim Senden weiter, aus
//      den Spektren und ohne Wartezeit; die Kachel der Flex wird beim
//      Senden nicht geschrieben;
//   4. statt der orangen TX-Flaeche nur ein Streifen oben;
//   5. Zweiton-Test und abgewaehlter Schalter: live wie bisher;
//   6. „TX passband in RX colour" ist ein eigener Schalter (Betreiber:
//      „als option die gruene grafik auch in der bandwith"), beide stehen
//      im Zahnrad des Panadapters.
//
// Seit 2026-11-28 ausserdem: die TX-Box oben ist in die Skala gelegt und
// geglaettet, neben ihr steht im Wasserfall die letzte Empfangszeile, und
// die Spektrumlinie laesst sich in Stufen geglaettet zeichnen. Je Fall die
// Gegenprobe ohne die Aenderung gefahren.
//
// Gegenprobe gefahren (2026-11-20): die drei Tore im Datenweg
// (updateSpectrumLinear, zeigeFremdeWasserfallzeile, pushWaterfallRow) und
// der Streifen in drawTxFilterOverlay per Patch herausgenommen -> die Faelle
// 2, 3a, 3b und 4 fallen; Patch zurueckgenommen -> gruen.

#include <QElapsedTimer>
#include <QtTest/QtTest>
#include <QApplication>
#include <QImage>
#include <QPainter>
#include <cmath>

#include "core/AppSettings.h"
#include "core/WdspTypes.h"
#include "gui/PanadapterApplet.h"
#include "gui/SpectrumWidget.h"

#include <QMenu>

using namespace Longpath;

namespace {

constexpr double kMitteHz  = 14075000.0;
constexpr double kSpanneHz = 3200.0;
constexpr int    kBins     = 1024;

// Flacher Boden mit einem Traeger bei `toneBin` -- das Empfangsbild.
QVector<float> empfang(int toneBin)
{
    QVector<float> bins(kBins, 1e-12f);   // ~ -120 dBm
    bins[toneBin] = 1e-8f;                // ~ -80 dBm
    return bins;
}

// Die Flaeche, die die Flex beim Senden liefert: alles hoch.
QVector<float> sendeflaeche()
{
    return QVector<float>(kBins, 1e-6f);  // ~ -60 dBm ueberall
}

void einrichten(SpectrumWidget& w)
{
    w.setDisplayWidthOverrideForTest(800);
    w.setFrequencyRange(kMitteHz, kSpanneHz);
    w.setDdcCenterFrequency(kMitteHz);
    w.setSampleRate(kSpanneHz);
    w.setVfoFrequency(kMitteHz - 1500.0);
    w.setSpectrumDetector(SpectrumDetector::Peak);
    w.setSpectrumAveraging(SpectrumAveraging::None);
    w.setWaterfallDetector(SpectrumDetector::Peak);
    w.setWaterfallAveraging(SpectrumAveraging::None);
}

void fuettern(SpectrumWidget& w, const QVector<float>& bins)
{
    w.updateSpectrumLinear(0, bins, 2.0, 0.0);
}

// Bildpunkt der staerksten Stelle.
int spitze(const QVector<float>& bild)
{
    return int(std::max_element(bild.begin(), bild.end()) - bild.begin());
}

}  // namespace

class TestPanadapterBeimSenden : public QObject {
    Q_OBJECT
private slots:
    void init() { AppSettings::instance().clear(); }

    // 1 ──────────────────────────────────────────────────────────────────
    void abWerkAnUndAbwahlBleibt()
    {
        {
            SpectrumWidget w;
            w.loadSettings();
            QVERIFY(!w.holdReceivePictureOnTx());   // ab Werk live
            QVERIFY(w.txPassbandLikeRx());
            QVERIFY(!w.haeltEmpfangsbild());       // im Empfang nichts halten
            QVERIFY(!w.zeigtSendestreifen());
            w.setHoldReceivePictureOnTx(true);
            w.setTxPassbandLikeRx(false);
            w.saveSettings();
        }
        SpectrumWidget w2;
        w2.loadSettings();
        QVERIFY(w2.holdReceivePictureOnTx());
        QVERIFY(!w2.txPassbandLikeRx());
    }

    // 2 ──────────────────────────────────────────────────────────────────
    void spurBleibtBeimSendenStehenUndLaeuftDanachWeiter()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        fuettern(w, empfang(300));
        const QVector<float> empfangsbild = w.renderedPixels();
        QVERIFY(!empfangsbild.isEmpty());

        // TX-Box 14,073600 bis 14,074400 MHz: von 800 Punkten (ab
        // 14,073400 MHz, 4 Hz je Punkt) die Punkte 50 bis 249.
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);
        QCOMPARE(empfangsbild.size(), 800);

        w.setMoxOverlay(true);
        QVERIFY(w.haeltEmpfangsbild());
        for (int rahmen = 0; rahmen < 3; ++rahmen) {
            fuettern(w, sendeflaeche());
            const QVector<float> bild = w.renderedPixels();
            // Neben der Box: das Empfangsbild.
            for (int x : {0, 40, 260, 500, 799}) {
                QCOMPARE(bild[x], empfangsbild[x]);
            }
            // In der Box: die Aussendung (~ -60 dBm statt ~ -120).
            for (int x : {60, 150, 240}) {
                QVERIFY2(bild[x] > empfangsbild[x] + 20.0f
                         || bild[x] > -65.0f,
                         "das Signal schlaegt in der TX-Box nicht aus");
            }
        }

        // Nachlauf: direkt nach dem Senden noch gehalten ...
        w.setMoxOverlay(false);
        QVERIFY(w.haeltEmpfangsbild());
        fuettern(w, sendeflaeche());
        QCOMPARE(w.renderedPixels(), empfangsbild);

        // ... nach 400 ms wieder Empfang.
        QTRY_VERIFY_WITH_TIMEOUT(!w.haeltEmpfangsbild(), 1500);
        fuettern(w, empfang(700));
        QVERIFY(w.renderedPixels() != empfangsbild);
    }

    // 2b ─────────────────────────────────────────────────────────────────
    // Das eigene Signal liegt weit ueber der Empfangsskala (an der Flex
    // -56 dBm bei oben -91). Es muss im Bild bleiben, mit seiner Dynamik.
    void signalInDerTxBoxBleibtImBild()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.setDbmRange(-116.0f, -91.0f);
        constexpr float kZiel = -96.0f;   // ein Fuenftel unter oben
        fuettern(w, empfang(900));
        const QVector<float> empfangsbild = w.renderedPixels();
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);

        // Box = Punkte 50..249 = Bins 64..319: links laut, rechts 10 dB leiser.
        QVector<float> laut(kBins, 1e-12f);
        for (int b = 64; b < 192; ++b) { laut[b] = 1e-6f; }
        for (int b = 192; b < 320; ++b) { laut[b] = 1e-7f; }
        QVector<float> leise = laut;
        for (float& v : leise) { v *= 0.1f; }

        for (int durchgang = 0; durchgang < 2; ++durchgang) {
            w.setMoxOverlay(true);
            fuettern(w, laut);
            const float links  = w.renderedPixels()[90];
            const float rechts = w.renderedPixels()[220];
            QVERIFY2(qAbs(links - kZiel) < 0.5f,
                     qPrintable(QStringLiteral("links %1 dBm").arg(links)));
            // 40 dB Aussendung auf 20 dB Skala: 10 dB werden 5 dB.
            QVERIFY(qAbs((links - rechts) - 5.0f) < 0.5f);
            QCOMPARE(w.renderedPixels()[500], empfangsbild[500]);

            // Leiser gesprochen: die Linie sinkt, sie wird nicht nachgezogen.
            fuettern(w, leise);
            QVERIFY(qAbs(w.renderedPixels()[90] - (kZiel - 5.0f)) < 0.5f);
            w.setMoxOverlay(false);
            QTRY_VERIFY_WITH_TIMEOUT(!w.haeltEmpfangsbild(), 1500);
            fuettern(w, empfang(900));
        }

        // Schwaches vor dem ersten Laut wird nicht aufgeblasen.
        QVector<float> schwach = laut;
        for (float& v : schwach) { v *= 1e-5f; }   // links ~ -110 dBm
        w.setMoxOverlay(true);
        fuettern(w, schwach);
        QVERIFY(w.renderedPixels()[90] <= -109.0f);
    }

    // 2d ─────────────────────────────────────────────────────────────────
    // Pegel vom Geraet (21:28): Spitze -44, normale Sprache -65, Pause
    // -86 dBm bei einer Skala -116 bis -91. Sprache muss sichtbar ueber
    // dem Rand stehen, die Pause am Rand.
    void normaleSpracheStehtSichtbarInDerTxBox()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.setDbmRange(-116.0f, -91.0f);
        fuettern(w, empfang(900));
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);

        QVector<float> bins(kBins, 1e-12f);
        auto pegel = [](float dbmUm60) {   // relativ zu 1e-6 = -60 dBm
            return 1e-6f * std::pow(10.0f, (dbmUm60 + 60.0f) / 10.0f);
        };
        for (int b = 64; b < 128; ++b)  { bins[b] = pegel(-44.0f); }
        for (int b = 128; b < 192; ++b) { bins[b] = pegel(-65.0f); }
        for (int b = 192; b < 320; ++b) { bins[b] = pegel(-86.0f); }

        w.setMoxOverlay(true);
        fuettern(w, bins);
        const float spitze  = w.renderedPixels()[70];
        const float sprache = w.renderedPixels()[125];
        const float pause   = w.renderedPixels()[210];
        QVERIFY2(qAbs(spitze - (-96.0f)) < 0.5f,
                 qPrintable(QStringLiteral("Spitze %1").arg(spitze)));
        QVERIFY2(sprache > -110.0f && sprache < -102.0f,
                 qPrintable(QStringLiteral("Sprache %1").arg(sprache)));
        QVERIFY2(pause < -115.0f,
                 qPrintable(QStringLiteral("Pause %1").arg(pause)));
    }

    // 2e ─────────────────────────────────────────────────────────────────
    // „Oben zu viele Spitzen": Obertoene alle 100 Hz duerfen nicht als
    // Kamm erscheinen.
    void obertoeneInDerTxBoxWerdenGeglaettet()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.setDbmRange(-116.0f, -91.0f);
        fuettern(w, empfang(900));
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);

        QVector<float> kamm(kBins, 1e-12f);
        for (int b = 64; b < 320; ++b) {
            kamm[b] = (b % 32 < 6) ? 1e-6f : 1e-8f;   // -60 / -80 dBm
        }
        w.setMoxOverlay(true);
        fuettern(w, kamm);
        float tief = 0.0f, hoch = -200.0f;
        for (int x = 80; x <= 220; ++x) {
            tief = qMin(tief, w.renderedPixels()[x]);
            hoch = qMax(hoch, w.renderedPixels()[x]);
        }
        QVERIFY2(hoch - tief < 2.0f,
                 qPrintable(QStringLiteral("Kamm %1 dB").arg(hoch - tief)));
        QVERIFY(hoch > -110.0f);   // und bleibt sichtbar
    }

    // 2g ─────────────────────────────────────────────────────────────────
    // „Light soll eher das langsamste sein, alle anderen Stufen koennen
    // schon schneller werden": je Stufe folgt die Linie rascher.
    void staerkereGlaettungFolgtSchneller()
    {
        // Wie weit ist die Linie 300 ms nach einem Sprung gekommen (0..1)?
        auto weg = [](int stufe) {
            SpectrumWidget w;
            einrichten(w);
            w.setSpectrumAveraging(SpectrumAveraging::LogRecursive);
            w.setSpectrumTraceSmoothing(stufe);
            // Erst rasch auf dem Boden einschwingen, dann traege stellen.
            w.setSpectrumAverageTimeMs(10);
            for (int i = 0; i < 4; ++i) {
                fuettern(w, QVector<float>(kBins, 1e-12f));
                QTest::qWait(120);
            }
            fuettern(w, QVector<float>(kBins, 1e-12f));
            const float vorher = w.renderedPixels().value(400);
            w.setSpectrumAverageTimeMs(2500);
            QTest::qWait(300);
            fuettern(w, QVector<float>(kBins, 1e-8f));
            return (w.renderedPixels().value(400) - vorher) / 40.0f;
        };
        const float aus = weg(0);
        const float light = weg(1);
        const float medium = weg(2);
        const float stark = weg(3);
        const float sehrStark = weg(4);
        // 2500 ms: nach 0,3 s gut ein Zehntel.
        QVERIFY2(light > 0.08f && light < 0.2f, qPrintable(QString::number(light)));
        QVERIFY2(qAbs(aus - light) < 0.04f, qPrintable(QString::number(aus)));
        QVERIFY2(medium > light + 0.07f, qPrintable(QString::number(medium)));
        QVERIFY2(stark > medium + 0.12f, qPrintable(QString::number(stark)));
        QVERIFY2(sehrStark > stark + 0.12f, qPrintable(QString::number(sehrStark)));
    }

    // 2f ─────────────────────────────────────────────────────────────────
    // „Generell, empfangen, viel zu viele Spitzen": waehlbar geglaettet
    // gezeichnet; Messwerte und schmale Traeger bleiben.
    void empfangslinieLaesstSichGlaetten()
    {
        {
            SpectrumWidget w;
            w.loadSettings();
            QCOMPARE(w.spectrumTraceSmoothing(), 0);   // ab Werk wie bisher
            einrichten(w);
            QVector<float> gras(kBins, 1e-12f);
            for (int b = 0; b < kBins; b += 3) { gras[b] = 1e-11f; }
            gras[800] = 1e-6f;                   // schmaler Traeger
            fuettern(w, gras);
            const QVector<float> roh = w.renderedPixels();
            QCOMPARE(w.glaetteFuerBild(roh), roh);

            w.setSpectrumTraceSmoothing(2);
            const QVector<float> bild = w.glaetteFuerBild(roh);
            auto hub = [](const QVector<float>& v) {
                float tief = 0.0f, hoch = -200.0f;
                for (int x = 100; x < 500; ++x) {
                    tief = qMin(tief, v[x]);
                    hoch = qMax(hoch, v[x]);
                }
                return hoch - tief;
            };
            QVERIFY(hub(roh) > 8.0f);
            QVERIFY2(hub(bild) < 2.0f,
                     qPrintable(QStringLiteral("Hub %1 dB").arg(hub(bild))));
            const int traeger = 800 * 800 / kBins;
            float spitze = -200.0f;
            for (int x = traeger - 3; x <= traeger + 3; ++x) {
                spitze = qMax(spitze, bild[x]);
            }
            QVERIFY2(spitze > bild[300] + 25.0f,
                     qPrintable(QStringLiteral("Traeger %1").arg(spitze)));
            QCOMPARE(w.renderedPixels(), roh);   // Messung unberuehrt

            // Jede Stufe glaettet mindestens so stark wie die davor.
            float vorher = hub(roh);
            for (int stufe = 1; stufe < SpectrumWidget::kGlaettungStufen; ++stufe) {
                w.setSpectrumTraceSmoothing(stufe);
                const float jetzt = hub(w.glaetteFuerBild(roh));
                QVERIFY2(jetzt <= vorher + 0.01f,
                         qPrintable(QStringLiteral("Stufe %1: %2 nach %3")
                                        .arg(stufe).arg(jetzt).arg(vorher)));
                vorher = jetzt;
            }
            w.setSpectrumTraceSmoothing(3);

            // Beim Senden bleibt die TX-Box, wie sie gezeichnet wird.
            w.setHoldReceivePictureOnTx(true);
            w.setTxMode(DSPMode::DIGU);
            w.setTxFilterRange(100, 900);
            w.setMoxOverlay(true);
            fuettern(w, gras);
            const QVector<float> tx = w.renderedPixels();
            const QVector<float> txBild = w.glaetteFuerBild(tx);
            for (int x = 60; x < 240; ++x) { QCOMPARE(txBild[x], tx[x]); }
            w.saveSettings();
        }
        SpectrumWidget w2;
        w2.loadSettings();
        QCOMPARE(w2.spectrumTraceSmoothing(), 3);
    }

    // 2g ─────────────────────────────────────────────────────────────────
    // TUNE und gleich darauf MOX: das Bild aus der kurzen Pause lag zu
    // tief. Dann gilt das Bild von vorher; nach laengerem Empfang oder
    // anderem Ausschnitt das neue.
    void kurzesNachtastenBehaeltDasEmpfangsbild()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        fuettern(w, empfang(300));
        const QVector<float> gut = w.renderedPixels();
        QVector<float> tief = empfang(300);
        for (float& v : tief) { v *= 0.15f; }   // rund 8 dB darunter

        auto sendenDannPause = [&](int pauseMs) {
            w.setMoxOverlay(true);
            const QVector<float> gehalten = w.renderedPixels();
            w.setMoxOverlay(false);
            QTest::qWait(pauseMs);
            fuettern(w, tief);
            return gehalten;
        };

        QCOMPARE(sendenDannPause(700), gut);
        QVERIFY(w.renderedPixels() != gut);      // Pause zeigt live
        QCOMPARE(sendenDannPause(700), gut);     // zweimal kurz nachgetastet
        QCOMPARE(sendenDannPause(2300), gut);

        // Nach mehr als zwei Sekunden Empfang gilt, was dann da steht.
        const QVector<float> neu = w.renderedPixels();
        QVERIFY(neu != gut);
        QCOMPARE(sendenDannPause(700), neu);

        // Kurz nachgetastet, aber anderer Ausschnitt: das neue Bild.
        w.setFrequencyRange(kMitteHz + 400.0, kSpanneHz);
        fuettern(w, tief);
        const QVector<float> verschoben = w.renderedPixels();
        w.setMoxOverlay(true);
        QCOMPARE(w.renderedPixels(), verschoben);
    }

    // 2c ─────────────────────────────────────────────────────────────────
    // Mit der Empfangsmittelung von 2,5 s fielen die Spitzen in der Box
    // nur um 1,7 dB je Sekunde. Die Box faellt schnell, der Empfang
    // bleibt, wie eingestellt.
    void spitzenInDerTxBoxFallenSchnell()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.setSpectrumAveraging(SpectrumAveraging::Recursive);
        w.setSpectrumAverageTimeMs(2500);
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);

        const QVector<float> laut(kBins, 1e-6f);    // ~ -60 dBm
        const QVector<float> still(kBins, 1e-12f);  // ~ -120 dBm

        // Empfang: 400 ms nach dem lauten Bild kaum gefallen.
        fuettern(w, laut);
        const float rxVorher = w.renderedPixels()[150];
        QTest::qWait(400);
        fuettern(w, still);
        QVERIFY(rxVorher - w.renderedPixels()[150] < 2.0f);

        // Gehalten wird ein ruhiges Bild: der Fusz der Box liegt auf
        // seinem Grund, darueber braucht das Signal Platz zum Fallen.
        w.setSpectrumAveraging(SpectrumAveraging::None);
        fuettern(w, still);
        w.setSpectrumAveraging(SpectrumAveraging::Recursive);

        w.setMoxOverlay(true);
        fuettern(w, laut);
        const float txVorher = w.renderedPixels()[150];
        QTest::qWait(400);
        fuettern(w, still);
        const float gefallen = txVorher - w.renderedPixels()[150];
        QVERIFY2(gefallen > 6.0f,
                 qPrintable(QStringLiteral("nur %1 dB gefallen").arg(gefallen)));
    }

    // 3a ─────────────────────────────────────────────────────────────────
    void flexKachelnWerdenBeimSendenNichtGeschrieben()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.resize(900, 500);
        const QVector<float> zeile(600, 100.0f);
        const double tief = kMitteHz - kSpanneHz / 2.0;
        const double hoch = kMitteHz + kSpanneHz / 2.0;

        w.zeigeFremdeWasserfallzeile(zeile, tief, hoch);
        const quint64 vorher = w.waterfallRowsWrittenForTest();
        QVERIFY(vorher > 0);

        w.setMoxOverlay(true);
        for (int i = 0; i < 5; ++i) {
            w.zeigeFremdeWasserfallzeile(zeile, tief, hoch);
        }
        QCOMPARE(w.waterfallRowsWrittenForTest(), vorher);

        w.setMoxOverlay(false);
        QTRY_VERIFY_WITH_TIMEOUT(!w.haeltEmpfangsbild(), 1500);
        w.zeigeFremdeWasserfallzeile(zeile, tief, hoch);
        QCOMPARE(w.waterfallRowsWrittenForTest(), vorher + 1);
    }

    // 3b ─────────────────────────────────────────────────────────────────
    // Weg 1 (2026-11-28): gehalten wird nur die obere Linie, der
    // abgeleitete Wasserfall laeuft beim Senden weiter.
    void abgeleiteteZeilenLaufenBeimSenden()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.resize(900, 500);
        w.setWfUpdatePeriodMs(20);
        for (int i = 0; i < 10; ++i) {
            fuettern(w, empfang(300));
            QTest::qWait(10);
        }
        QTRY_VERIFY_WITH_TIMEOUT(w.waterfallRowsWrittenForTest() > 0, 2000);

        w.setMoxOverlay(true);
        const quint64 beimTasten = w.waterfallRowsWrittenForTest();
        for (int i = 0; i < 10; ++i) {
            fuettern(w, sendeflaeche());
            QTest::qWait(20);
        }
        QVERIFY(w.waterfallRowsWrittenForTest() > beimTasten);
    }

    // 3d ─────────────────────────────────────────────────────────────────
    // „Unten bei RX und TX der gleiche blaue Hintergrund": neben der
    // TX-Box steht die letzte Empfangszeile, in der Box die Aussendung.
    void nebenDerTxBoxStehtDieLetzteEmpfangszeile()
    {
        for (const bool halten : {true, false}) {
            SpectrumWidget w;
            einrichten(w);
            w.setHoldReceivePictureOnTx(halten);
            w.resize(900, 500);
            w.setWfUpdatePeriodMs(20);
            // Box 200..1000 Hz von 3200: 6 bis 31 Prozent der Breite.
            w.setTxMode(DSPMode::DIGU);
            w.setTxFilterRange(100, 900);
            for (int i = 0; i < 15; ++i) {
                fuettern(w, empfang(900));
                QTest::qWait(20);
            }
            const QVector<quint8> rx = w.wfZeilenstufenForTest();
            QVERIFY(rx.size() > 100);

            w.setMoxOverlay(true);
            const quint64 beimTasten = w.waterfallRowsWrittenForTest();
            for (int i = 0; i < 25; ++i) {
                fuettern(w, sendeflaeche());
                QTest::qWait(20);
            }
            QVERIFY(w.waterfallRowsWrittenForTest() > beimTasten + 3);
            const QVector<quint8> tx = w.wfZeilenstufenForTest();
            QCOMPARE(tx.size(), rx.size());
            const int n = rx.size();
            const int drin = n * 18 / 100;
            QVERIFY(tx[drin] != rx[drin]);
            int anders = 0;
            for (int x = 0; x < n; ++x) {
                if (x >= n * 5 / 100 && x <= n * 33 / 100) { continue; }
                if (tx[x] != rx[x]) { ++anders; }
            }
            if (halten) {
                QCOMPARE(anders, 0);
            } else {
                QVERIFY(anders > n / 2);   // ohne Halten wie bisher live
            }
        }
    }

    // 3e ─────────────────────────────────────────────────────────────────
    // 2026-11-29: „der Wasserfall (blau) soll sich nicht veraendern, man
    // sieht sehr gut den Unterschied zwischen TX und RX." Eine einzige
    // wiederholte Zeile gibt glatte Streifen. Neben der Box laufen darum
    // die letzten Empfangszeilen weiter -- mit ihrer Koernung.
    void nebenDerTxBoxLaeuftDieEmpfangsstrukturWeiter()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.resize(900, 500);
        w.setWfUpdatePeriodMs(20);
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);
        const double tief = kMitteHz - kSpanneHz / 2.0;
        const double hoch = kMitteHz + kSpanneHz / 2.0;
        // Jede Empfangskachel anders: ein heller Block, rechts der Box,
        // der wandert.
        auto kachel = [](int i) {
            QVector<float> k(600, 100.0f);
            for (int x = 300 + i * 12; x < 306 + i * 12; ++x) { k[x] = 200.0f; }
            return k;
        };
        auto neben = [](const QVector<quint8>& zeile) {
            return zeile.mid(zeile.size() * 36 / 100);
        };

        fuettern(w, empfang(900));
        QList<QVector<quint8>> rx;
        for (int i = 0; i < 12; ++i) {
            w.zeigeFremdeWasserfallzeile(kachel(i), tief, hoch);
            rx.append(neben(w.wfZeilenstufenForTest()));
        }
        QVERIFY(rx.first() != rx.last());
        // Ganz junge Zeilen gelten beim Tasten als Umschaltstoerung.
        QTest::qWait(600);

        auto senden = [&]() {
            QList<QVector<quint8>> zeilen;
            quint64 stand = w.waterfallRowsWrittenForTest();
            for (int i = 0; i < 40; ++i) {
                fuettern(w, sendeflaeche());
                QTest::qWait(20);
                if (w.waterfallRowsWrittenForTest() != stand) {
                    stand = w.waterfallRowsWrittenForTest();
                    zeilen.append(neben(w.wfZeilenstufenForTest()));
                }
            }
            return zeilen;
        };

        w.setMoxOverlay(true);
        const QList<QVector<quint8>> tx = senden();
        QVERIFY(tx.size() >= 8);
        QList<QVector<quint8>> verschiedene;
        for (const QVector<quint8>& z : tx) {
            QVERIFY2(rx.contains(z), "eine Zeile, die nie empfangen wurde");
            if (!verschiedene.contains(z)) { verschiedene.append(z); }
        }
        QVERIFY2(verschiedene.size() >= 6,
                 qPrintable(QStringLiteral("nur %1 verschiedene Zeilen")
                                .arg(verschiedene.size())));

        // Gleich nach dem Senden ist der Empfaenger noch nicht erholt:
        // diese Kachel darf beim Nachtasten nicht in den Vorrat.
        w.setMoxOverlay(false);
        const QVector<float> taub(600, 5.0f);
        w.zeigeFremdeWasserfallzeile(taub, tief, hoch);
        // Die taube Kachel steht nicht im Bild (2026-12-01): es laeuft der
        // Empfang von vorher weiter, und ihr Wert kommt nie in den Vorrat.
        const QVector<quint8> taubeZeile = neben(w.wfZeilenstufenForTest());
        QVERIFY(rx.contains(taubeZeile));
        w.setMoxOverlay(true);
        const QList<QVector<quint8>> nochmal = senden();
        QVERIFY(!nochmal.isEmpty());
        for (const QVector<quint8>& z : nochmal) {
            QVERIFY2(rx.contains(z), "die taube Kachel kam in den Vorrat");
        }
    }

    // 3e2 ────────────────────────────────────────────────────────────────
    // 2026-12-01, FLEX-8400, MOX in kurzen Stoessen (0,6 bis 4,4 s): ueber
    // die ganze Breite laufen schwarze Zeilen im Wasserfall. Eine Zeile, die
    // bis auf die Box schwarz ist, gibt es im Empfang dieser Kacheln nicht.
    void kurzeStoesseGebenKeineSchwarzenZeilen()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.resize(900, 500);
        w.setWfUpdatePeriodMs(20);
        w.setForeignRowThrottle(true);
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);
        const double tief = kMitteHz - kSpanneHz / 2.0;
        const double hoch = kMitteHz + kSpanneHz / 2.0;
        int zaehler = 0;
        auto kachel = [&zaehler]() {
            QVector<float> k(600, 100.0f);
            for (int x = 0; x < k.size(); ++x) {
                k[x] += float((x * 7 + zaehler * 13) % 9) - 4.0f;
            }
            for (int x = 300; x < 306; ++x) { k[x] = 200.0f; }
            ++zaehler;
            return k;
        };
        int schwarz = 0, geschrieben = 0;
        quint64 stand = w.waterfallRowsWrittenForTest();
        auto beobachten = [&]() {
            const quint64 jetzt = w.waterfallRowsWrittenForTest();
            if (jetzt == stand) { return; }
            stand = jetzt;
            ++geschrieben;
            const QVector<quint8> z = w.wfZeilenstufenForTest();
            const int n = z.size();
            int hell = 0;
            for (int x = 0; x < n; ++x) {
                if (x >= n * 5 / 100 && x <= n * 33 / 100) { continue; }
                if (z[x] > 10) { ++hell; }
            }
            if (hell < n / 10) { ++schwarz; }
        };
        // Gleich nach dem Senden ist der Empfaenger noch taub: die Kacheln
        // der ersten 400 ms liegen weit unter dem Empfangsboden.
        auto empfangen = [&](int ms, int taubMs = 0) {
            // Die taube Zeit nach der Uhr, nicht nach Durchlaeufen: auf einem
            // traegen Rechner (macOS-CI, 2026-12-14) dauerten 400 ms laenger
            // als die Ruhezeit des Widgets.
            QElapsedTimer uhr;
            uhr.start();
            for (int t = 0; t < ms; t += 5) {
                if (t % 20 == 0) {
                    fuettern(w, empfang(300));
                    if (uhr.elapsed() < taubMs) {
                        w.zeigeFremdeWasserfallzeile(
                            QVector<float>(600, 5.0f), tief, hoch);
                    } else {
                        w.zeigeFremdeWasserfallzeile(kachel(), tief, hoch);
                    }
                }
                QTest::qWait(5);
                beobachten();
            }
        };
        auto senden = [&](int ms) {
            w.setMoxOverlay(true);
            for (int t = 0; t < ms; t += 5) {
                if (t % 20 == 0) { fuettern(w, sendeflaeche()); }
                QTest::qWait(5);
                beobachten();
            }
            w.setMoxOverlay(false);
        };
        empfangen(1500);
        for (int ms : {600, 300, 1100, 150}) {
            senden(ms);
            empfangen(1200, 400);
        }
        QVERIFY(geschrieben > 100);
        QVERIFY2(schwarz == 0,
                 qPrintable(QStringLiteral("%1 von %2 Zeilen schwarz")
                                .arg(schwarz).arg(geschrieben)));
    }

    // 3f ─────────────────────────────────────────────────────────────────
    // 2026-11-29, FLEX-8400: TUNE, eine Sekunde spaeter MOX -- Linie
    // angehoben, zwei helle Querstreifen. Was in dem Augenblick zwischen
    // Tastendruck und Sendemeldung hereinkommt, ist kein Empfang.
    void umschaltstoerungBeimTastenKommtNichtInsBild()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.resize(900, 500);
        w.setWfUpdatePeriodMs(20);
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);
        const double tief = kMitteHz - kSpanneHz / 2.0;
        const double hoch = kMitteHz + kSpanneHz / 2.0;
        auto neben = [](const QVector<quint8>& zeile) {
            return zeile.mid(zeile.size() * 36 / 100);
        };
        const QVector<float> ruhig(600, 60.0f);
        const QVector<float> grell(600, 220.0f);

        for (int i = 0; i < 16; ++i) {
            fuettern(w, empfang(500));
            w.zeigeFremdeWasserfallzeile(ruhig, tief, hoch);
            QTest::qWait(50);
        }
        const QVector<float> empfangsbild = w.renderedPixels();

        // Die Stoerung, und gleich danach meldet das Geraet „sendet".
        fuettern(w, sendeflaeche());
        w.zeigeFremdeWasserfallzeile(grell, tief, hoch);
        const QVector<quint8> grelleZeile = neben(w.wfZeilenstufenForTest());
        QVERIFY(w.renderedPixels() != empfangsbild);   // Voraussetzung
        w.setMoxOverlay(true);

        quint64 stand = w.waterfallRowsWrittenForTest();
        int gesehen = 0;
        for (int i = 0; i < 25; ++i) {
            fuettern(w, sendeflaeche());
            QTest::qWait(20);
            const QVector<float> bild = w.renderedPixels();
            for (int x : {0, 300, 500, 799}) {
                QCOMPARE(bild.value(x), empfangsbild.value(x));
            }
            if (w.waterfallRowsWrittenForTest() != stand) {
                stand = w.waterfallRowsWrittenForTest();
                ++gesehen;
                QVERIFY2(neben(w.wfZeilenstufenForTest()) != grelleZeile,
                         "die Umschaltstoerung steht im Wasserfall");
            }
        }
        QVERIFY(gesehen >= 5);
    }

    // 3g ─────────────────────────────────────────────────────────────────
    // „Die Linien im orangenen Bereich sind jetzt eigenartig": die
    // Spitzenhaltung des Empfangs lief als zweite Linie durch die Box.
    void inDerTxBoxLaeuftKeineZweiteLinie()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.setPeakHoldEnabled(true);
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);   // Punkte 50 bis 249
        const QVector<float> lauterBoden(kBins, 1e-8f);
        fuettern(w, lauterBoden);
        fuettern(w, lauterBoden);
        w.setMoxOverlay(true);
        const QVector<float> eigenes(kBins, 1e-5f);   // steigt in der Box
        for (int i = 0; i < 3; ++i) { fuettern(w, eigenes); }

        const QVector<float> spur = w.glaetteFuerBild(w.renderedPixels());
        const QVector<float> spitzen = w.spitzenFuerBild();
        QCOMPARE(spitzen.size(), spur.size());
        QVERIFY(qAbs(spur.value(150) - spur.value(600)) > 3.0f);  // Box live
        for (int x : {51, 100, 150, 248}) {
            QCOMPARE(spitzen.value(x), spur.value(x));
        }
    }

    // 3i ─────────────────────────────────────────────────────────────────
    // 2026-11-29, FLEX-8400: „faellt total in den keller, bei tune und mox
    // ... sollte natuerlich auf dem gleichen niveau sein wie die andere
    // linie".
    void inDerTxBoxBleibtDerGrundAufEmpfangshoehe()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);   // Punkte 50 bis 249
        const QVector<float> boden(kBins, 1e-10f);
        fuettern(w, boden);
        fuettern(w, boden);
        const float grund = w.renderedPixels().value(600);

        w.setMoxOverlay(true);
        QVector<float> stimme(kBins, 1e-14f);   // Sendepause: fast nichts
        for (int b = 150; b < 260; ++b) { stimme[b] = 1e-6f; }
        for (int i = 0; i < 4; ++i) { fuettern(w, stimme); }

        const QVector<float> bild = w.renderedPixels();
        QVERIFY2(qAbs(bild.value(60) - grund) < 1.0f,
                 qPrintable(QStringLiteral("Box %1, Empfang %2")
                                .arg(bild.value(60)).arg(grund)));
        QVERIFY2(bild.value(160) > grund + 10.0f, "das Signal steigt nicht");
    }

    // 3j ─────────────────────────────────────────────────────────────────
    // 2026-11-29, FLEX-8400 mit 1 W: „meine signale sind nach oben hin
    // deutlich kleiner als alle anderen". Die lauteste Stelle reicht immer
    // bis oben, auch wenn sie nur wenig ueber dem Empfangsgrund liegt.
    void leisesEigenesSignalReichtSoHochWieLautes()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);   // Punkte 50 bis 249
        const QVector<float> boden(kBins, 1e-10f);   // -100 dBm

        auto gipfelBeiPegel = [&](float linear) {
            w.setMoxOverlay(false);
            fuettern(w, boden);
            w.setMoxOverlay(true);
            QVector<float> stimme(kBins, 1e-14f);
            for (int b = 150; b < 260; ++b) { stimme[b] = linear; }
            for (int i = 0; i < 3; ++i) { fuettern(w, stimme); }
            return w.renderedPixels().value(160);
        };
        const float laut  = gipfelBeiPegel(1e-4f);      // -40 dBm
        const float leise = gipfelBeiPegel(3.16e-8f);   // -75 dBm
        QVERIFY2(qAbs(laut - leise) < 1.0f,
                 qPrintable(QStringLiteral("laut %1, leise %2")
                                .arg(laut).arg(leise)));
    }

    // 3k ─────────────────────────────────────────────────────────────────
    // Ein einzelner Knack beim Tasten darf die Aussendung danach nicht
    // klein halten.
    void einKnackHaeltDasSignalNichtKlein()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);
        fuettern(w, QVector<float>(kBins, 1e-10f));
        QVector<float> knack(kBins, 1e-14f);
        QVector<float> stimme = knack;
        for (int b = 150; b < 260; ++b) {
            knack[b] = 1e-4f;       // -40 dBm
            stimme[b] = 1.6e-6f;    // -58 dBm
        }
        w.setMoxOverlay(true);
        fuettern(w, knack);
        const float oben = w.renderedPixels().value(160);
        for (int i = 0; i < 40; ++i) {
            QTest::qWait(100);
            fuettern(w, stimme);
        }
        const float danach = w.renderedPixels().value(160);
        QVERIFY2(qAbs(oben - danach) < 2.0f,
                 qPrintable(QStringLiteral("Knack %1, Stimme danach %2")
                                .arg(oben).arg(danach)));
    }

    // 3h ─────────────────────────────────────────────────────────────────
    // 2026-11-29, FLEX-8400, 40 m LSB: TUNE mit 0,7 W, die orange Box blieb
    // leer. Der Abstimmtraeger liegt neben dem Sendefilter und fiel damit
    // unter das gehaltene Empfangsbild.
    void tuneTraegerNebenDerBoxWirdGezeigt()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.resize(900, 500);
        w.setWfUpdatePeriodMs(20);
        w.setVfoFrequency(kMitteHz);        // Traeger bei Punkt 400
        w.setTxMode(DSPMode::LSB);
        w.setTxFilterRange(100, 900);       // Box: Punkte 175 bis 374
        const double tief = kMitteHz - kSpanneHz / 2.0;
        const double hoch = kMitteHz + kSpanneHz / 2.0;
        const QVector<float> ruhig(600, 60.0f);
        const QVector<float> boden(kBins, 1e-12f);
        for (int i = 0; i < 14; ++i) {
            fuettern(w, boden);
            w.zeigeFremdeWasserfallzeile(ruhig, tief, hoch);
            QTest::qWait(50);
        }
        const float empfangAmTraeger = w.renderedPixels().value(400);
        QVector<float> traeger = boden;
        traeger[512] = 1e-6f;               // genau auf der Frequenz

        // MOX ohne TUNE: neben der Box bleibt der Empfang stehen.
        w.setMoxOverlay(true);
        fuettern(w, traeger);
        QCOMPARE(w.renderedPixels().value(400), empfangAmTraeger);
        w.setMoxOverlay(false);

        fuettern(w, boden);
        w.setTuneTraeger(true);
        w.setMoxOverlay(true);
        for (int i = 0; i < 20; ++i) {
            fuettern(w, traeger);
            QTest::qWait(20);
        }
        const QVector<float> bild = w.renderedPixels();
        QVERIFY2(bild.value(400) > empfangAmTraeger + 20.0f,
                 "der Abstimmtraeger fehlt im Bild");
        int breit = 0;
        for (int x = 370; x <= 430; ++x) {
            if (bild.value(x) > empfangAmTraeger + 20.0f) { ++breit; }
        }
        QVERIFY2(breit >= 3 && breit <= 24,
                 qPrintable(QStringLiteral("%1 Punkte breit").arg(breit)));
        const QVector<quint8> zeile = w.wfZeilenstufenForTest();
        const int n = zeile.size();
        QVERIFY2(int(zeile.value(n / 2)) > int(zeile.value(n * 5 / 16)) + 30,
                 "der Abstimmtraeger fehlt im Wasserfall");
    }

    // 3c ─────────────────────────────────────────────────────────────────
    // Die Flex liefert beim Senden keine Kacheln: das Spektrum uebernimmt
    // sofort, nicht erst nach zwei Sekunden. Nach dem Senden wartet es
    // wieder auf die Kachel.
    void flexSpektrumUebernimmtBeimSendenSofort()
    {
        SpectrumWidget w;
        einrichten(w);
        w.resize(900, 500);
        w.setWfUpdatePeriodMs(20);
        const QVector<float> kachel(600, 100.0f);
        const double tief = kMitteHz - kSpanneHz / 2.0;
        const double hoch = kMitteHz + kSpanneHz / 2.0;

        fuettern(w, empfang(300));
        w.zeigeFremdeWasserfallzeile(kachel, tief, hoch);
        const quint64 mitKachel = w.waterfallRowsWrittenForTest();
        for (int i = 0; i < 10; ++i) {
            fuettern(w, empfang(300));
            QTest::qWait(20);
        }
        QCOMPARE(w.waterfallRowsWrittenForTest(), mitKachel);  // nur die Kachel

        w.setMoxOverlay(true);
        for (int i = 0; i < 20; ++i) {
            fuettern(w, sendeflaeche());
            QTest::qWait(20);
        }
        QVERIFY2(w.waterfallRowsWrittenForTest() > mitKachel + 3,
                 "beim Senden steht der Wasserfall");

        // Laenger als zwei Sekunden senden, dann loslassen: das Spektrum
        // darf nicht in die Luecke bis zur ersten Kachel schreiben.
        for (int i = 0; i < 90; ++i) {
            fuettern(w, sendeflaeche());
            QTest::qWait(20);
        }
        w.setMoxOverlay(false);
        const quint64 beimLoslassen = w.waterfallRowsWrittenForTest();
        for (int i = 0; i < 15; ++i) {
            fuettern(w, empfang(300));
            QTest::qWait(20);
        }
        QCOMPARE(w.waterfallRowsWrittenForTest(), beimLoslassen);
        QVERIFY(w.fremdeWasserfallquelleForTest());
    }

    // 4 ──────────────────────────────────────────────────────────────────
    void streifenStattOrangerFlaeche()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.resize(800, 400);
        w.setVfoFrequency(14074000.0);
        w.setFrequencyRange(14075750.0, 3500.0);
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 2900);
        w.setTxFilterVisible(true);
        w.setMoxOverlay(true);
        QVERIFY(w.zeigtSendestreifen());

        const QRect r(0, 0, 800, 300);
        const auto malen = [&]() {
            QImage img(800, 300, QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
            QPainter p(&img);
            w.paintTxOverlayForTest(p, r);
            return img;
        };
        const int xMitte = 400;   // 14.0757 MHz, mitten im TX-Bereich

        const QImage streifen = malen();
        QVERIFY2(qAlpha(streifen.pixel(xMitte, 1)) > 150,
                 "oben ueber dem Sendebereich muss der Streifen stehen");
        QCOMPARE(qAlpha(streifen.pixel(xMitte, 150)), 0);   // keine Flaeche

        // Gegenstueck: abgewaehlt -> die alte Flaeche, auch wenn das
        // Bild weiter gehalten wird (zwei getrennte Schalter).
        w.setTxPassbandLikeRx(false);
        QVERIFY(w.haeltEmpfangsbild());
        QVERIFY(!w.zeigtSendestreifen());
        const QImage flaeche = malen();
        QVERIFY(qAlpha(flaeche.pixel(xMitte, 150)) > 0);

        // Und umgekehrt: Bild live, Durchlass trotzdem gruen.
        w.setTxPassbandLikeRx(true);
        w.setHoldReceivePictureOnTx(false);
        QVERIFY(!w.haeltEmpfangsbild());
        QVERIFY(w.zeigtSendestreifen());
        QCOMPARE(qAlpha(malen().pixel(xMitte, 150)), 0);
    }

    // 6 ──────────────────────────────────────────────────────────────────
    void beideSchalterStehenImZahnrad()
    {
        PanadapterApplet applet(QStringLiteral("A"));
        SpectrumWidget* sw = applet.spectrumWidget();
        QVERIFY(sw);
        QMenu* m = applet.buildDisplayMenuForTesting();
        QVERIFY(m);
        QAction* halten = nullptr;
        QAction* gruen = nullptr;
        for (QAction* a : m->actions()) {
            if (a->text() == QStringLiteral("Hold receive picture while transmitting")) {
                halten = a;
            }
            if (a->text() == QStringLiteral("TX passband in RX colour")) {
                gruen = a;
            }
        }
        QVERIFY2(halten && gruen, "beide Haken stehen im Zahnrad");
        QVERIFY(halten->isCheckable() && !halten->isChecked());
        QVERIFY(gruen->isCheckable() && gruen->isChecked());

        halten->trigger();
        QVERIFY(sw->holdReceivePictureOnTx());
        gruen->trigger();
        QVERIFY(!sw->txPassbandLikeRx());

        // Die Glaettung: fuenf Stufen, genau eine gewaehlt.
        QMenu* glatt = nullptr;
        for (QAction* a : m->actions()) {
            if (a->text() == QStringLiteral("Trace smoothing")) { glatt = a->menu(); }
        }
        QVERIFY2(glatt, "Untermenue Trace smoothing fehlt");
        const QList<QAction*> stufen = glatt->actions();
        QCOMPARE(stufen.size(), SpectrumWidget::kGlaettungStufen);
        QVERIFY(stufen[0]->isChecked());
        stufen[3]->trigger();
        QCOMPARE(sw->spectrumTraceSmoothing(), 3);
        stufen[0]->trigger();
        QCOMPARE(sw->spectrumTraceSmoothing(), 0);
        delete m;

        // Die Geschwindigkeit: fuenf Stufen ueber der Mittelungszeit.
        auto tempoMenue = [](QMenu* menue) -> QMenu* {
            for (QAction* a : menue->actions()) {
                if (a->text() == QStringLiteral("Trace speed")) { return a->menu(); }
            }
            return nullptr;
        };
        sw->setSpectrumAveraging(SpectrumAveraging::Recursive);
        sw->setSpectrumAverageTimeMs(2500);
        std::unique_ptr<QMenu> m2(applet.buildDisplayMenuForTesting());
        QMenu* tempo = tempoMenue(m2.get());
        QVERIFY2(tempo, "Untermenue Trace speed fehlt");
        QVERIFY(tempo->menuAction()->isEnabled());
        const QList<QAction*> tempi = tempo->actions();
        QCOMPARE(tempi.size(), 5);
        QVERIFY(tempi[4]->isChecked());
        const int zeiten[] = {50, 150, 350, 1000, 2500};
        for (int i = 0; i < 5; ++i) {
            tempi[i]->trigger();
            QCOMPARE(sw->spectrumAverageTimeMs(), zeiten[i]);
        }

        // Ein Wert aus dem Setup steht als eigener, angehakter Eintrag da.
        sw->setSpectrumAverageTimeMs(30);
        m2.reset(applet.buildDisplayMenuForTesting());
        tempo = tempoMenue(m2.get());
        QVERIFY(tempo);
        QCOMPARE(tempo->actions().size(), 6);
        QCOMPARE(tempo->actions().last()->text(), QStringLiteral("Custom (30 ms)"));
        QVERIFY(tempo->actions().last()->isChecked());

        // Ohne Mittelung gibt es nichts einzustellen.
        sw->setSpectrumAveraging(SpectrumAveraging::None);
        m2.reset(applet.buildDisplayMenuForTesting());
        tempo = tempoMenue(m2.get());
        QVERIFY(tempo);
        QVERIFY(!tempo->menuAction()->isEnabled());
    }

    // 5a ─────────────────────────────────────────────────────────────────
    // 2026-11-30: Zoomen und Schwenken beim Senden. Das gehaltene Bild lag
    // in Bildpunkten; neben der TX-Box standen danach falsche Frequenzen.
    // Hier ohne neue Rahmen, wie an der Flex ohne Empfangsdaten.
    void zoomBeimSendenZeigtDieRichtigenFrequenzen()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        // Box -1400 bis -600 Hz: in den Ausschnitten unten ausserhalb.
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);
        fuettern(w, empfang(900));          // Signal bei +1214 Hz
        const QVector<float> empfangsbild = w.renderedPixels();
        const float grund = empfangsbild[0];
        QVERIFY(qAbs(spitze(empfangsbild) - 703) <= 1);
        w.setMoxOverlay(true);

        // Hineingezoomt: 0 bis 1600 Hz, 2 Hz je Punkt.
        w.setFrequencyRange(kMitteHz + 800.0, 1600.0);
        QVERIFY2(qAbs(spitze(w.renderedPixels()) - 606) <= 1,
                 qPrintable(QString::number(spitze(w.renderedPixels()))));

        // Herausgezoomt: -3200 bis +3200 Hz. Ausserhalb des gehaltenen
        // Bildes liegt die Linie auf dem Grund.
        w.setFrequencyRange(kMitteHz, 6400.0);
        QVERIFY(qAbs(spitze(w.renderedPixels()) - 551) <= 1);
        for (int x : {0, 100, 198, 601, 799}) {
            QCOMPARE(w.renderedPixels()[x], grund);
        }

        // Zurueck: wieder genau das Empfangsbild.
        w.setFrequencyRange(kMitteHz, kSpanneHz);
        QCOMPARE(w.renderedPixels(), empfangsbild);

        // Geschwenkt, mit Sendedaten danach: 0 bis 3200 Hz.
        w.setFrequencyRange(kMitteHz + 1600.0, kSpanneHz);
        fuettern(w, sendeflaeche());
        const QVector<float> nach = w.renderedPixels();
        QVERIFY(qAbs(nach[303] - empfangsbild[703]) < 0.5f
                || qAbs(nach[302] - empfangsbild[703]) < 0.5f
                || qAbs(nach[304] - empfangsbild[703]) < 0.5f);
        QCOMPARE(nach[500], grund);
        QCOMPARE(nach[703], grund);

        // Nachlauf: dasselbe Bild, dieselben Frequenzen.
        w.setMoxOverlay(false);
        fuettern(w, sendeflaeche());
        QVERIFY(qAbs(spitze(w.renderedPixels()) - 303) <= 1);
    }

    // Zwischen dem letzten Empfangsrahmen und dem Tasten verstellt.
    void zoomKurzVorDemTastenStimmtAuch()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        fuettern(w, empfang(900));
        w.setFrequencyRange(kMitteHz + 800.0, 1600.0);
        w.setMoxOverlay(true);
        QVERIFY(qAbs(spitze(w.renderedPixels()) - 606) <= 1);
    }

    // Neue Fensterbreite oder neue FFT-Groesse mitten im Senden.
    void breiteUndFftWechselBeimSenden()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        // Box -1400 bis -600 Hz: in den Ausschnitten unten ausserhalb.
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);
        fuettern(w, empfang(900));
        const float grund = w.renderedPixels()[0];
        const float oben = w.renderedPixels()[spitze(w.renderedPixels())];
        w.setMoxOverlay(true);
        const QVector<float> doppelt(2 * kBins, 1e-6f);
        fuettern(w, doppelt);               // FFT neu geplant
        w.setFrequencyRange(kMitteHz + 800.0, 1600.0);
        for (int i = 0; i < 3; ++i) { fuettern(w, doppelt); }
        QVERIFY(qAbs(spitze(w.renderedPixels()) - 606) <= 1);
        QCOMPARE(w.renderedPixels()[703], grund);

        w.setDisplayWidthOverrideForTest(600);
        fuettern(w, doppelt);
        QCOMPARE(w.renderedPixels().size(), 600);
        const int x = spitze(w.renderedPixels());
        QVERIFY2(qAbs(x - 455) <= 1, qPrintable(QString::number(x)));
        QVERIFY(w.renderedPixels()[x] > oben - 6.0f);
    }

    // Der Fusz der TX-Box bleibt auf dem Grund der gehaltenen Linie, auch
    // wenn drei Viertel davon nach dem Herauszoomen aufgefuellt sind.
    void fuszDerTxBoxBleibtNachDemZoomAufDemGrund()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setSampleRate(4.0 * kSpanneHz);
        w.setHoldReceivePictureOnTx(true);
        w.setDbmRange(-140.0f, -40.0f);
        fuettern(w, empfang(540));
        const float grund = w.renderedPixels()[0];
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);
        w.setMoxOverlay(true);
        w.setFrequencyRange(kMitteHz, 4.0 * kSpanneHz);
        // Box -1400..-600 Hz, 16 Hz je Punkt: Punkte 312 bis 362. Nur die
        // linke Haelfte bekommt Sendesignal.
        QVector<float> tx(kBins, 1e-12f);
        for (int b = 400; b < 432; ++b) { tx[b] = 1e-6f; }
        fuettern(w, tx);
        const QVector<float> bild = w.renderedPixels();
        QVERIFY(bild[320] > grund + 20.0f);
        QVERIFY2(qAbs(bild[355] - grund) < 0.5f,
                 qPrintable(QStringLiteral("%1 statt %2")
                                .arg(bild[355]).arg(grund)));
    }

    // Wasserfall: die Empfangszeilen neben der Box wandern mit.
    void wasserfallNebenDerTxBoxFolgtDemAusschnitt()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.resize(900, 500);
        w.setWfUpdatePeriodMs(20);
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);
        for (int i = 0; i < 15; ++i) {
            fuettern(w, empfang(900));
            QTest::qWait(20);
        }
        auto hellste = [](const QVector<quint8>& z, int ab) {
            return int(std::max_element(z.begin() + ab, z.end()) - z.begin());
        };
        auto zeileNach = [&](double mitte, double breite) {
            w.setFrequencyRange(mitte, breite);
            const quint64 vorher = w.waterfallRowsWrittenForTest();
            for (int i = 0; i < 40
                 && w.waterfallRowsWrittenForTest() < vorher + 3; ++i) {
                fuettern(w, sendeflaeche());
                QTest::qWait(25);
            }
            return w.wfZeilenstufenForTest();
        };
        w.setMoxOverlay(true);

        // 0 bis 1600 Hz: die Box liegt links ausserhalb.
        const QVector<quint8> nah = zeileNach(kMitteHz + 800.0, 1600.0);
        const int n = nah.size();
        QVERIFY(n > 100);
        const int x1 = hellste(nah, 0);
        QVERIFY2(qAbs(x1 - n * 1214 / 1600) <= n / 50,
                 qPrintable(QStringLiteral("%1 von %2").arg(x1).arg(n)));

        // -3200 bis +3200 Hz: rechts neben dem alten Bild liegt Grund.
        const QVector<quint8> weit = zeileNach(kMitteHz, 6400.0);
        const int x2 = hellste(weit, n / 2);
        QVERIFY(qAbs(x2 - n * (1214 + 3200) / 6400) <= n / 50);
        QCOMPARE(weit[n * 9 / 10], weit[n * 95 / 100]);
        QVERIFY(weit[n * 9 / 10] < weit[x2]);
    }

    // RADE hat wie SSB ein oberes und ein unteres Seitenband; die TX-Box
    // lag bei RADE_L ueber dem Traeger (2026-11-30).
    void radeUntenLiegtUnterDemTraeger()
    {
        for (const auto& [mode, unten] :
             {std::pair{DSPMode::RADE_L, true}, {DSPMode::RADE_U, false}}) {
            SpectrumWidget w;
            einrichten(w);
            w.setVfoFrequency(kMitteHz);
            w.setHoldReceivePictureOnTx(true);
            w.setDbmRange(-140.0f, -40.0f);
            fuettern(w, empfang(900));
            const float grund = w.renderedPixels()[0];
            w.setTxMode(mode);
            w.setTxFilterRange(650, 1450);
            w.setMoxOverlay(true);
            fuettern(w, sendeflaeche());
            // 4 Hz je Punkt, Traeger bei Punkt 400: unten 38..237,
            // oben 562..761.
            const QVector<float> bild = w.renderedPixels();
            QCOMPARE(bild[140] > grund + 20.0f, unten);
            QCOMPARE(bild[660] > grund + 20.0f, !unten);
        }
    }

    // Die Delle eines Notch steckt schon im gehaltenen Bild. Im Nachlauf
    // wurde sie bei jedem Rahmen noch einmal hineingerechnet, und beim
    // Tasten galt ein Bild ganz ohne Delle (2026-11-30).
    void notchDelleBleibtBeimHaltenEinfach()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(true);
        w.setTxMode(DSPMode::DIGU);
        w.setTxFilterRange(100, 900);       // Notch ausserhalb der Box
        SpectrumWidget::NotchMarker n;
        n.id = 1;
        n.freqMhz = (kMitteHz + 800.0) / 1e6;
        n.widthHz = 200.0;
        w.setNotchMarkers({n});
        w.setNotchGlobalEnabled(true);
        w.setVisualNotchEnabled(true);
        fuettern(w, empfang(900));
        QTest::qWait(600);
        fuettern(w, empfang(900));
        const QVector<float> mitDelle = w.renderedPixels();
        QVERIFY(mitDelle[600] < mitDelle[100] - 3.0f);

        w.setMoxOverlay(true);
        QCOMPARE(w.renderedPixels()[600], mitDelle[600]);
        fuettern(w, sendeflaeche());
        QCOMPARE(w.renderedPixels()[600], mitDelle[600]);
        w.setMoxOverlay(false);
        for (int i = 0; i < 3; ++i) { fuettern(w, sendeflaeche()); }
        QVERIFY(w.haeltEmpfangsbild());
        QCOMPARE(w.renderedPixels()[600], mitDelle[600]);
    }

    // 5 ──────────────────────────────────────────────────────────────────
    void zweitonTestBleibtLive()
    {
        SpectrumWidget w;
        einrichten(w);
        fuettern(w, empfang(300));
        const QVector<float> empfangsbild = w.renderedPixels();

        w.setTestingIMD(true);
        w.setMoxOverlay(true);
        QVERIFY(!w.haeltEmpfangsbild());
        QVERIFY(!w.zeigtSendestreifen());
        fuettern(w, sendeflaeche());
        QVERIFY(w.renderedPixels() != empfangsbild);
    }

    void abgewaehltLaeuftLiveWieBisher()
    {
        SpectrumWidget w;
        einrichten(w);
        w.setHoldReceivePictureOnTx(false);
        fuettern(w, empfang(300));
        const QVector<float> empfangsbild = w.renderedPixels();

        w.setMoxOverlay(true);
        QVERIFY(!w.haeltEmpfangsbild());
        fuettern(w, sendeflaeche());
        QVERIFY(w.renderedPixels() != empfangsbild);
    }
};

QTEST_MAIN(TestPanadapterBeimSenden)
#include "tst_panadapter_beim_senden.moc"
