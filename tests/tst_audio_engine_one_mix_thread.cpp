// =================================================================
// tests/tst_audio_engine_one_mix_thread.cpp  (Longpath)
// =================================================================
// no-port-check: Longpath-original test infrastructure.
//
// 2026-11-28: nur EIN Thread treibt den Mischer.
//
// MasterMixer fuehrt Ringe und Lesezeiger ohne Schloss. Mit einem
// Funkgeraet ruft der DSP-Thread rxBlockReady(); Kiwi-, Flex- und
// SunSDR-Ton entstehen im Oberflaechen-Thread und gingen bis dahin
// direkt hinein -- zwei Threads in denselben Zeigern. Jetzt werden sie
// dem Misch-Thread nachgereicht.
//
// Der Anti-VOX-Ausgang wird synchron aus dem Zug heraus gemeldet
// (DirectConnection) und verraet darum, welcher Thread gezogen hat.
// =================================================================

#include <QtTest/QtTest>
#include <QSemaphore>
#include <QThread>

#include "core/AudioEngine.h"
#include "core/IAudioBus.h"
#include "core/audio/MasterMixer.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#include "fakes/FakeAudioBus.h"

#include <atomic>
#include <memory>
#include <vector>

using namespace Longpath;

namespace {

// 100 ms bei 24 kHz: reichlich, damit der Wandler etwas hergibt.
QByteArray ton24k(int frames = 2400)
{
    std::vector<float> s(static_cast<size_t>(frames) * 2, 0.25f);
    return QByteArray(reinterpret_cast<const char*>(s.data()),
                      static_cast<qsizetype>(s.size() * sizeof(float)));
}

// Ein Misch-Thread wie der DSP-Thread: ein Objekt, das darin lebt.
struct MixThread {
    QThread thread;
    QObject* context = new QObject;

    MixThread()
    {
        context->moveToThread(&thread);
        QObject::connect(&thread, &QThread::finished,
                         context, &QObject::deleteLater);
        thread.start();
    }
    ~MixThread()
    {
        thread.quit();
        thread.wait();
    }
    // Wartet, bis alles bisher Eingereihte abgearbeitet ist.
    void settle()
    {
        QMetaObject::invokeMethod(context, [] {},
                                  Qt::BlockingQueuedConnection);
    }
};

} // namespace

class TstAudioEngineOneMixThread : public QObject {
    Q_OBJECT

private:
    struct Harness {
        std::unique_ptr<RadioModel> radio;
        AudioEngine* engine{nullptr};
        std::atomic<QThread*> drainedOn{nullptr};
        std::atomic<int> drains{0};
    };

    std::unique_ptr<Harness> makeHarness()
    {
        auto h = std::make_unique<Harness>();
        h->radio = std::make_unique<RadioModel>();
        h->engine = h->radio->audioEngine();

        auto speakers = std::make_unique<FakeAudioBus>(QStringLiteral("FakeSpeakers"));
        AudioFormat fmt;
        fmt.sampleRate = 48000;
        fmt.channels = 2;
        fmt.sample = AudioFormat::Sample::Float32;
        speakers->open(fmt);
        h->engine->setSpeakersBusForTest(std::move(speakers));
        h->radio->configureStreamPool(/*userDdcCount*/ 1, /*maxSlices*/ 1,
                                      /*defaultRateHz*/ 192000);

        Harness* raw = h.get();
        connect(h->engine, &AudioEngine::antiVoxBlockReady, h->engine,
                [raw](const float*, int) {
                    raw->drainedOn.store(QThread::currentThread());
                    raw->drains.fetch_add(1);
                },
                Qt::DirectConnection);
        return h;
    }

private slots:

    void foreignAudioIsMixedOnTheMixThread_data()
    {
        QTest::addColumn<bool>("flex");
        QTest::newRow("kiwi") << false;
        QTest::newRow("flex") << true;
    }

    void foreignAudioIsMixedOnTheMixThread()
    {
        QFETCH(bool, flex);
        auto h = makeHarness();
        QCOMPARE(h->radio->addSlice(), 0);
        MixThread mix;
        h->engine->setMixThreadContext(mix.context);

        const QByteArray block = ton24k();
        if (flex) {
            h->engine->setFlexAudioSourceEnabled(0, true);
        } else {
            h->engine->setKiwiSdrAudioSourceEnabled(0, true);
        }
        for (int i = 0; i < 4; ++i) {
            if (flex) {
                h->engine->feedFlexAudioData(
                    0, reinterpret_cast<const float*>(block.constData()),
                    2400, 24000);
            } else {
                h->engine->feedKiwiSdrAudioData(0, block, 1.0f);
            }
        }
        mix.settle();

        QVERIFY(h->drains.load() > 0);
        QCOMPARE(h->drainedOn.load(), &mix.thread);
        h->engine->setMixThreadContext(nullptr);
    }

    // Ohne Misch-Thread (kein Funkgeraet) und nach dem Abmelden bleibt
    // alles beim Rufenden.
    void withoutAMixThreadTheCallerMixes()
    {
        auto h = makeHarness();
        QCOMPARE(h->radio->addSlice(), 0);
        h->engine->setKiwiSdrAudioSourceEnabled(0, true);
        for (int i = 0; i < 4; ++i) {
            h->engine->feedKiwiSdrAudioData(0, ton24k(), 1.0f);
        }
        QVERIFY(h->drains.load() > 0);
        QCOMPARE(h->drainedOn.load(), QThread::currentThread());

        MixThread mix;
        h->engine->setMixThreadContext(mix.context);
        h->engine->setMixThreadContext(nullptr);
        h->drains.store(0);
        h->engine->feedKiwiSdrAudioData(0, ton24k(), 1.0f);
        QVERIFY(h->drains.load() > 0);
        QCOMPARE(h->drainedOn.load(), QThread::currentThread());
    }

    // Wird eine Quelle abgeschaltet, waehrend noch ein Block unterwegs
    // ist, darf er den Platz nicht zum Schrankenmitglied machen: es kaeme
    // nie wieder etwas nach, und der ganze Ton staende.
    void aLateBlockAfterSwitchOffDoesNotHoldTheMix()
    {
        auto h = makeHarness();
        QCOMPARE(h->radio->addSlice(), 0);
        MixThread mix;
        h->engine->setMixThreadContext(mix.context);
        h->engine->setKiwiSdrAudioSourceEnabled(0, true);

        QSemaphore blocked;
        QSemaphore release;
        QMetaObject::invokeMethod(mix.context, [&] {
            blocked.release();
            release.acquire();
        }, Qt::QueuedConnection);
        blocked.acquire();

        for (int i = 0; i < 4; ++i) {
            h->engine->feedKiwiSdrAudioData(0, ton24k(), 1.0f);
        }
        h->engine->removeKiwiSdrAudioSource(0);
        release.release();
        mix.settle();

        QCOMPARE(h->engine->masterMixForTest().producingSliceCount(), 0);
        QCOMPARE(h->engine->antiVoxMixForTest().producingSliceCount(), 0);
        h->engine->setMixThreadContext(nullptr);
    }

    // 2026-11-30: auch der Mithoerton kommt nicht mehr vom Sende-Faden in
    // den Mischer; der Misch-Thread holt ihn ab.
    void theMonitorIsPutIntoTheMixByTheMixThread()
    {
        auto h = makeHarness();
        h->engine->setTxMonitorEnabled(true);
        const std::vector<float> mono(64, 0.5f);
        h->engine->txMonitorBlockReady(mono.data(), 64);

        std::vector<float> out(128, 0.0f);
        QCOMPARE(h->engine->masterMixForTest().tryDrain(out.data(), 64), 0);
        h->engine->takeMonitorBlocksForTest();
        QCOMPARE(h->engine->masterMixForTest().tryDrain(out.data(), 64), 64);
    }

    // Der Misch-Thread liest die Scheibe nicht selbst: Stummschalten und
    // Entfernen muessen trotzdem sofort wirken.
    void muteAndRemovalReachTheMixThread()
    {
        auto h = makeHarness();
        QCOMPARE(h->radio->addSlice(), 0);
        const int second = h->radio->addSlice(QString(), true);
        QCOMPARE(second, 1);
        float peak = 0.0f;
        connect(h->engine, &AudioEngine::antiVoxBlockReady, h->engine,
                [&peak](const float* d, int frames) {
                    for (int i = 0; i < frames * 2; ++i) {
                        peak = std::max(peak, std::abs(d[i]));
                    }
                },
                Qt::DirectConnection);
        const std::vector<float> block(2 * 512, 0.25f);
        const auto run = [&](int sliceId) {
            h->drains.store(0);
            for (int i = 0; i < 6; ++i) {
                h->engine->rxBlockReady(sliceId, block.data(), 512);
            }
            peak = 0.0f;
            h->engine->rxBlockReady(sliceId, block.data(), 512);
        };

        run(0);
        QVERIFY(peak > 0.1f);
        h->radio->sliceById(0)->setMuted(true);
        run(0);
        QCOMPARE(peak, 0.0f);
        h->radio->sliceById(0)->setMuted(false);
        run(0);
        QVERIFY(peak > 0.1f);

        h->radio->removeSlice(second);
        QVERIFY(h->radio->sliceById(second) == nullptr);
        run(second);
        QCOMPARE(h->drains.load(), 0);
    }

    // Eine Kiwi-Scheibe jenseits dessen, was das Funkgeraet traegt, findet
    // ihren Platz schon vor -- die Tabelle wird nicht im Betrieb umgebaut.
    void slotsForExtraSlicesStandUpFront()
    {
        auto h = makeHarness();
        for (int id = 0; id < 32; ++id) {
            QVERIFY(h->engine->masterMixForTest().hasSlice(id));
            QVERIFY(h->engine->antiVoxMixForTest().hasSlice(id));
        }
    }
};

QTEST_MAIN(TstAudioEngineOneMixThread)
#include "tst_audio_engine_one_mix_thread.moc"
