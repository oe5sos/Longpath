// no-port-check: Longpath-eigener Pruefstand.
// =================================================================
// tests/tst_flex_ton_nach_fremdversuch.cpp  (Longpath)
// =================================================================
//
// Flex-Ton erreicht den Lautsprecher -- auch nach einem gescheiterten
// Verbindungsversuch mit einem OpenHPSDR-Geraet.
//
// Betreiber am 2026-12-01 an der FLEX-8400: GAR KEIN Ton, kein Abstimmen,
// keine Rechner-NR, kein RTTY. Das Protokoll von 10:53 zeigt die Kette:
//
//   10:54:58  Verbinden mit der ANVELINA PRO 3 (ausgeschaltet, „Host is
//             down") -- dabei wird der Strompool eingerichtet, und die
//             Frequenzwache von Scheibe 0 haengt sich an.
//   10:55:18  die Anvelina faellt weg, die Flex verbindet sich und nimmt
//             Scheibe 0 als Ziel („Flex-Ton auf Scheibe 0").
//   10:55:20  „die Maschine gewinnt": Scheibe 0 bekommt die Frequenz der
//             Flex -- und die alte Frequenzwache legt sie dabei auf einen
//             echten Strom („Placement: slice 0 … NewStream stream=0").
//   danach    flexControllableSlice() verwirft die Scheibe, weil sie jetzt
//             einem echten Geraet zu gehoeren scheint: kein Ton, „Abstimmen
//             verworfen — Zielscheibe 0 … streamIndex 0".
//
// Nachgestellt ohne Geraet: eine Null-Verbindung haengt die Frequenzwache
// an, der Pool wird eingerichtet und wieder geloest (der gescheiterte
// Versuch), dann meldet sich die „Flex" an, die Maschine setzt die
// Frequenz, und Flex-Tonpakete kommen herein.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-01 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest/QtTest>

#include <cmath>
#include <memory>
#include <vector>

#include "core/AppSettings.h"
#include "core/AudioEngine.h"
#include "core/audio/AudioTapRing.h"
#include "core/IAudioBus.h"
#include "core/RadioConnection.h"
#include "gui/MainWindow.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#include "fakes/FakeAudioBus.h"

using namespace Longpath;

namespace {

// Eine Verbindung, die jeden Befehl verschluckt. Sie steht nur dafuer,
// dass RadioModel beim Anlegen der Scheibe die Frequenzwache anhaengt --
// so wie beim echten Verbindungsversuch mit der Anvelina.
class NullVerbindung : public RadioConnection {
public:
    NullVerbindung() : RadioConnection() {}
    void init() override {}
    void connectToRadio(const Longpath::RadioInfo&) override {}
    void disconnect() override {}
    void setReceiverFrequency(int, quint64) override {}
    void setTxFrequency(quint64) override {}
    void setActiveReceiverCount(int) override {}
    void setSampleRate(int) override {}
    void setAttenuator(int) override {}
    void setPreamp(bool) override {}
    void setTxDrive(int) override {}
    void setMox(bool) override {}
    void setAntennaRouting(AntennaRouting) override {}
    void sendTxIq(const float*, int) override {}
    void setTrxRelay(bool) override {}
    void setMicBoost(bool) override {}
    void setLineIn(bool) override {}
    void setMicTipRing(bool) override {}
    void setMicBias(bool) override {}
    void setLineInGain(int) override {}
    void setUserDigOut(quint8) override {}
    void setPuresignalRun(bool) override {}
    void setMicPTTDisabled(bool) override {}
    void setMicXlr(bool) override {}
    void setWatchdogEnabled(bool) override {}
};

/// 100 ms Ton wie von der Flex: 24 kHz Stereo, 700 Hz, Amplitude 0,3.
QVector<float> flexPaket(int& phase)
{
    QVector<float> v(2400 * 2);
    for (int i = 0; i < 2400; ++i) {
        const float s = 0.3f * float(std::sin(2.0 * M_PI * 700.0 * double(phase++) / 24000.0));
        v[2 * i] = v[2 * i + 1] = s;
    }
    return v;
}

float spitze(const QByteArray& b)
{
    const auto* f = reinterpret_cast<const float*>(b.constData());
    float p = 0.0f;
    for (qsizetype i = 0; i < b.size() / qsizetype(sizeof(float)); ++i) {
        p = std::max(p, std::fabs(f[i]));
    }
    return p;
}

} // namespace

class TstFlexTonNachFremdversuch : public QObject
{
    Q_OBJECT

private slots:

    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void init() { AppSettings::instance().clear(); }

    void flexTonNachGescheitertemOpenHpsdrVersuch()
    {
        MainWindow mw;
        RadioModel* rm = mw.radioModelForTest();
        QVERIFY(rm);

        // Lautsprecher zum Mitlesen.
        auto lautsprecher = std::make_unique<FakeAudioBus>(QStringLiteral("FakeSpeakers"));
        FakeAudioBus* ls = lautsprecher.get();
        AudioFormat fmt;
        fmt.sampleRate = 48000;
        fmt.channels = 2;
        fmt.sample = AudioFormat::Sample::Float32;
        lautsprecher->open(fmt);
        rm->audioEngine()->setSpeakersBusForTest(std::move(lautsprecher));

        // ── Der gescheiterte Versuch (Anvelina) ─────────────────────
        auto* conn = new NullVerbindung();
        rm->injectConnectionForTest(conn);
        rm->configureStreamPool(/*userDdcCount*/ 4, /*maxSlices*/ 4,
                                /*defaultRateHz*/ 192000);
        SliceModel* s = rm->activeSlice();
        if (!s) {
            rm->setActiveSlice(rm->addSlice());
            s = rm->activeSlice();
        }
        QVERIFY(s);
        s->setFrequency(3'632'000.0);
        // Die Anvelina faellt weg: Bindungen geloest, Verbindung weg.
        rm->releaseStreamBindings();
        rm->injectConnectionForTest(nullptr);
        QCOMPARE(s->streamIndex(), -1);

        // ── Die Flex meldet sich an und nimmt Scheibe 0 ─────────────
        emit rm->flexGuiClientRegistered(QStringLiteral("0x7ff3ae2c"));
        // „die Maschine gewinnt" -- ihre Frequenz auf die Scheibe.
        s->setFrequency(3'678'100.0);
        QVERIFY2(s->streamIndex() < 0,
                 qPrintable(QStringLiteral("die Flex-Scheibe hängt jetzt an Strom %1 -- "
                                           "flexControllableSlice() verwirft sie, kein Ton")
                                .arg(s->streamIndex())));

        // ── Und der Ton kommt am Lautsprecher an -- und an den
        //    Abgriffen (hier der des RTTY-Dekoders) ──────────────────
        AudioTapRing abgriff(48000);
        rm->audioEngine()->setRttyTap(&abgriff, s->sliceIndex());
        const int vorher = ls->pushCount();
        int phase = 0;
        for (int i = 0; i < 10; ++i) {
            emit rm->flexAudioSamplesReady(0x4000008u, flexPaket(phase));
            QTest::qWait(20);
        }
        QTest::qWait(200);
        QVERIFY2(ls->pushCount() > vorher, "am Lautsprecherbus kam nichts an");
        QVERIFY2(spitze(ls->buffer()) > 0.01f, "am Lautsprecherbus nur Stille");
        QVERIFY2(abgriff.available() > 0, "am RTTY-Abgriff kam nichts an");
        rm->audioEngine()->setRttyTap(nullptr, -1);

        delete conn;
    }
};

QTEST_MAIN(TstFlexTonNachFremdversuch)
#include "tst_flex_ton_nach_fremdversuch.moc"
