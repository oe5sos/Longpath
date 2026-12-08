// no-port-check: Longpath-original test file.
// =================================================================
// tests/tst_external_audio_nr.cpp  (Longpath)
// =================================================================
// Rauschminderung am Rechner fuer fremden Ton (Flex, Kiwi, SunSDR).
//
// Der Anlass: NR3 lief hier nie -- die rnnoise-Stufe verwirft Stereo
// still, und der Ton kam unveraendert hinten heraus. "Uebersetzt und
// stuerzt nicht ab" faellt so etwas nicht auf, darum wird GEMESSEN:
//
//   1. NR2, NR3, NR4: Stereo-Rauschen hinein, deutlich weniger hinaus,
//      beide Kanaele gleich -- in ungleich langen Stuecken, weil NR2 und
//      NR4 in festen Bloecken rechnen.
//   2. Aus (und NR1, die Geraete-NR): Bit fuer Bit unveraendert.
//   3. Das Messfenster fuers Protokoll: erst nach 5 s, mit den Zahlen,
//      die auch von aussen gemessen werden; ohne Verfahren keines.
//
// Modification history (Longpath):
//   2026-11-29 — Messfenster. Martin Fischer, KI-gestuetzt ueber
//                 Anthropic Claude (Claude Code).
//   2026-11-25 — Original fuer Longpath von Martin Fischer,
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest>
#include <QRegularExpression>

#include "core/AudioEngine.h"
#include "core/ExternalAudioNr.h"
#include "core/strip/NoiseReduction.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

using namespace Longpath;

namespace {

constexpr int kRate = 48000;
constexpr int kSeconds = 4;

std::vector<float> stereoNoise(int seconds = kSeconds)
{
    std::mt19937 rng(20261125);
    std::uniform_real_distribution<float> d(-0.05f, 0.05f);
    std::vector<float> v(static_cast<size_t>(kRate * seconds * 2));
    for (size_t i = 0; i < v.size(); i += 2) { v[i] = v[i + 1] = d(rng); }
    return v;
}

// Wie im Tonweg: Stuecke verschiedener Laenge, auch laenger als ein Block.
void run(ExternalAudioNr& nr, std::vector<float>& io)
{
    const int lengths[] = {128, 480, 37, 1500};
    const int frames = static_cast<int>(io.size() / 2);
    for (int pos = 0, k = 0; pos < frames; ++k) {
        const int n = std::min(lengths[k % 4], frames - pos);
        nr.process(io.data() + 2 * pos, n);
        pos += n;
    }
}

// Pegel der letzten Sekunde -- vorher lernen die Schaetzer noch.
double lastSecondRms(const std::vector<float>& v)
{
    double s = 0.0;
    const size_t from = v.size() - static_cast<size_t>(kRate * 2);
    for (size_t i = from; i < v.size(); ++i) { s += double(v[i]) * v[i]; }
    return std::sqrt(s / double(v.size() - from));
}

} // namespace

class TstExternalAudioNr : public QObject {
    Q_OBJECT

private slots:
    void noiseIsRemoved_data()
    {
        QTest::addColumn<int>("slot");
        QTest::addColumn<double>("minDb");
        QTest::newRow("NR2") << int(NrSlot::NR2) << 10.0;
        QTest::newRow("NR3") << int(NrSlot::NR3) << 10.0;
        QTest::newRow("NR4") << int(NrSlot::NR4) << 5.0;
    }

    void noiseIsRemoved()
    {
        QFETCH(int, slot);
        QFETCH(double, minDb);

        ExternalAudioNr nr;
        nr.setSlot(static_cast<NrSlot>(slot));
        if (!nr.isActive()) {
            QSKIP("Verfahren in diesem Bau nicht verfuegbar (WDSP/Modell)");
        }
        const auto in = stereoNoise();
        auto out = in;
        run(nr, out);

        const double db =
            20.0 * std::log10(lastSecondRms(in) / (lastSecondRms(out) + 1e-12));
        qInfo() << "Daempfung" << db << "dB";
        QVERIFY2(db >= minDb, qPrintable(QString::number(db)));
        for (size_t i = 0; i < out.size(); i += 2) {
            QCOMPARE(out[i], out[i + 1]);
        }
    }

    void measurementAfterFiveSeconds_data()
    {
        QTest::addColumn<int>("slot");
        QTest::newRow("NR2") << int(NrSlot::NR2);
        QTest::newRow("NR3") << int(NrSlot::NR3);
    }

    void measurementAfterFiveSeconds()
    {
        QFETCH(int, slot);
        ExternalAudioNr nr;
        nr.setSlot(static_cast<NrSlot>(slot));
        if (!nr.isActive()) {
            QSKIP("Verfahren in diesem Bau nicht verfuegbar (WDSP/Modell)");
        }

        // 4,9 s: noch nichts.
        auto kurz = stereoNoise(5);
        kurz.resize(static_cast<size_t>(kRate * 49 / 10 * 2));
        run(nr, kurz);
        QVERIFY(!nr.nimmMessung().has_value());

        nr.reset();
        const auto in = stereoNoise(5);
        auto out = in;
        run(nr, out);
        const auto m = nr.nimmMessung();
        QVERIFY(m.has_value());
        QVERIFY(!nr.nimmMessung().has_value());   // nur einmal

        // Eingang: gleichverteilt +-0,05 -> -30,8 dBFS.
        const double soll = 20.0 * std::log10(0.05 / std::sqrt(3.0));
        QVERIFY2(std::fabs(m->einDb - soll) < 0.3,
                 qPrintable(QString::number(m->einDb)));
        QVERIFY2(std::fabs(m->leiseEinDb - soll) < 0.6,
                 qPrintable(QString::number(m->leiseEinDb)));
        // Ausgang wie von aussen gemessen, ueber dieselben 5 s.
        double s = 0.0;
        for (const float v : out) { s += double(v) * v; }
        const double aussen = 10.0 * std::log10(s / double(out.size()) + 1e-20);
        QVERIFY2(std::fabs(m->ausDb - aussen) < 0.1,
                 qPrintable(QString::number(m->ausDb - aussen)));
        QVERIFY(m->leiseEinDb - m->leiseAusDb > 10.0);
        if (static_cast<NrSlot>(slot) == NrSlot::NR3) {
            QVERIFY(m->stimme >= 0.0f && m->stimme <= 1.0f);
        } else {
            QCOMPARE(m->stimme, -1.0f);
        }
    }

    void noMeasurementWhenOff()
    {
        ExternalAudioNr nr;
        auto io = stereoNoise(6);
        run(nr, io);
        QVERIFY(!nr.nimmMessung().has_value());
    }

    void switchingStartsANewWindow()
    {
        ExternalAudioNr nr;
        nr.setSlot(NrSlot::NR2);
        if (!nr.isActive()) { QSKIP("NR2 in diesem Bau nicht verfuegbar"); }
        auto a = stereoNoise(3);
        run(nr, a);
        nr.setSlot(NrSlot::NR4);
        auto b = stereoNoise(3);
        run(nr, b);
        QVERIFY(!nr.nimmMessung().has_value());
    }

    // Der Weg, den der Flex-Ton nimmt: eine Zeile beim Einschalten,
    // eine nach 5 s Ton, eine beim Ausschalten.
    void engineWritesTheLines()
    {
        ExternalAudioNr probe;
        probe.setSlot(NrSlot::NR3);
        if (!probe.isActive()) { QSKIP("NR3 in diesem Bau nicht verfuegbar"); }

        AudioEngine engine;
        QTest::ignoreMessage(QtInfoMsg, QRegularExpression(
            QStringLiteral("^Rechner-NR Scheibe 0: NR3 rechnet\\s*$")));
        engine.setExternalAudioNr(0, NrSlot::NR3, 1.0f);

        QTest::ignoreMessage(QtInfoMsg, QRegularExpression(QStringLiteral(
            "^Rechner-NR Scheibe 0 NR3: leise Stellen -[0-9.]+ -> -[0-9.]+ "
            "dBFS \\([0-9.]+ dB leiser\\), gesamt -[0-9.]+ -> -[0-9.]+ dBFS, "
            "Stimme erkannt [01]\\.[0-9]{2}")));
        const auto in = stereoNoise(5);
        constexpr int kStueckFrames = 480;
        for (size_t pos = 0; pos < in.size(); pos += kStueckFrames * 2) {
            QByteArray block(
                reinterpret_cast<const char*>(in.data() + pos),
                int(kStueckFrames * 2 * sizeof(float)));
            engine.wendeFremdtonRauschenAn(0, block);
        }

        QTest::ignoreMessage(QtInfoMsg, QRegularExpression(
            QStringLiteral("^Rechner-NR Scheibe 0: aus\\s*$")));
        engine.setExternalAudioNr(0, NrSlot::Off, 1.0f);
    }

    void offAndNr1PassThrough()
    {
        for (const NrSlot slot : {NrSlot::Off, NrSlot::NR1}) {
            ExternalAudioNr nr;
            nr.setSlot(slot);
            const auto in = stereoNoise();
            auto out = in;
            run(nr, out);
            QVERIFY(out == in);
        }
    }
};

QTEST_GUILESS_MAIN(TstExternalAudioNr)
#include "tst_external_audio_nr.moc"
