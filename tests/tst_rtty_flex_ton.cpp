// no-port-check: Longpath-eigener Pruefstand.
// =================================================================
// tests/tst_rtty_flex_ton.cpp  (Longpath)
// =================================================================
//
// Der Flex-Ton kommt beim RTTY-Dekoder an -- auch wenn die Verbindung
// erst NACH dem Fenster entsteht.
//
// Betreiber am 2026-12-01 an der FLEX-8400: die Rauschsperre hielt
// dicht, aber die Statistik stand fest auf „0.7 dB · NO LOCK", beide
// Balken gleich und unbewegt, auch mit SSB und FT4 im Durchlass. Der
// Dekoder bekam keinen Ton. Ablauf: App ohne Geraet gestartet, RTTY
// gedrueckt (keine Scheibe), dann verbunden.
//
// Nachgestellt ohne Geraet: das Fenster entsteht zuerst, danach die
// Scheibe und der Flex-Ton -- 24 kHz Stereo ueber feedFlexAudioData,
// genau der Weg aus MainWindow_Flex.cpp. Gesendet wird nichts.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-01 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest/QtTest>

#include <QLabel>
#include <QPlainTextEdit>

#include <memory>
#include <vector>

#include "core/AppSettings.h"
#include "core/AudioEngine.h"
#include "core/IAudioBus.h"
#include "core/RttyTx.h"
#include "gui/applets/RttyDecoderApplet.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#include "fakes/FakeAudioBus.h"

using namespace Longpath;

namespace {

/// RTTY wie die Flex ihn liefert: 24 kHz, Stereo, DIGL-Tonlage
/// (Mark 2125, Space 2295), Amplitude 0,5.
std::vector<float> flexRtty(const QString& text)
{
    RttyTxSource q(24000);
    q.vorbereitenToene(text, 2125, 2295, 45.45f);
    q.starten();
    std::vector<float> mono(static_cast<size_t>(q.proben()), 0.0f);
    q.pullSamples(mono.data(), int(mono.size()));
    std::vector<float> st(mono.size() * 2);
    for (size_t i = 0; i < mono.size(); ++i) { st[2 * i] = st[2 * i + 1] = mono[i]; }
    return st;
}

void lautsprecher(RadioModel& radio)
{
    auto speakers = std::make_unique<FakeAudioBus>(QStringLiteral("FakeSpeakers"));
    AudioFormat fmt;
    fmt.sampleRate = 48000;
    fmt.channels = 2;
    fmt.sample = AudioFormat::Sample::Float32;
    speakers->open(fmt);
    radio.audioEngine()->setSpeakersBusForTest(std::move(speakers));
    radio.configureStreamPool(/*userDdcCount*/ 1, /*maxSlices*/ 1,
                              /*defaultRateHz*/ 192000);
}

/// Den Ton in 100-ms-Paketen hineingeben, wie die Flex ihn schickt,
/// und dem Fenster Zeit lassen (Pumpe 50 ms, Dekoder auf eigenem Faden).
void spieleFlexTon(AudioEngine* ae, int sliceId, const std::vector<float>& st,
                   int nachlaufMs = 1500)
{
    const int frames = int(st.size() / 2);
    for (int i = 0; i < frames; i += 2400) {
        const int n = std::min(2400, frames - i);
        ae->feedFlexAudioData(sliceId, st.data() + 2 * i, n, 24000);
        // In Echtzeit, wie die Maschine: 100 ms Ton je 100 ms. Schneller
        // ueberliefe der Ring des Abgriffs (0,5 s), und der Lauf pruefte
        // ein Tempo, das es am Geraet nicht gibt.
        QTest::qWait(100);
    }
    QTest::qWait(nachlaufMs);
}

} // namespace

class TstRttyFlexTon : public QObject
{
    Q_OBJECT

private slots:

    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void init() { AppSettings::instance().clear(); }

    // ── Fenster zuerst, Verbindung danach -- Martins Ablauf ─────────
    void fensterVorDerVerbindung()
    {
        RadioModel radio;
        lautsprecher(radio);
        RttyDecoderApplet a(&radio);           // noch keine Scheibe

        QCOMPARE(radio.addSlice(), 0);         // jetzt kommt die Flex
        radio.setActiveSlice(0);
        SliceModel* s = radio.activeSlice();
        QVERIFY(s);
        s->setDspMode(DSPMode::DIGL);
        radio.audioEngine()->setFlexAudioSourceEnabled(0, true);

        const QString botschaft = QStringLiteral("CQ TEST DE DL1ABC DL1ABC K");
        spieleFlexTon(radio.audioEngine(), 0,
                      flexRtty(QStringLiteral("\r\n") + botschaft + QStringLiteral("\r\n")));
        const QString t = a.textAusgabeForTest()->toPlainText().simplified();
        qInfo().noquote() << "im Feld:" << t;
        QVERIFY2(t.contains(botschaft),
                 qPrintable(QStringLiteral("am Dekoder kam nichts an: »%1«").arg(t)));
    }

    // ── Verbindung zuerst, Fenster danach ───────────────────────────
    void verbindungVorDemFenster()
    {
        RadioModel radio;
        lautsprecher(radio);
        QCOMPARE(radio.addSlice(), 0);
        radio.setActiveSlice(0);
        radio.activeSlice()->setDspMode(DSPMode::DIGL);
        radio.audioEngine()->setFlexAudioSourceEnabled(0, true);

        RttyDecoderApplet a(&radio);
        const QString botschaft = QStringLiteral("CQ TEST DE OE5SOS OE5SOS K");
        spieleFlexTon(radio.audioEngine(), 0,
                      flexRtty(QStringLiteral("\r\n") + botschaft + QStringLiteral("\r\n")));
        const QString t = a.textAusgabeForTest()->toPlainText().simplified();
        qInfo().noquote() << "im Feld:" << t;
        QVERIFY2(t.contains(botschaft),
                 qPrintable(QStringLiteral("am Dekoder kam nichts an: »%1«").arg(t)));
    }

    // ── Ohne Ton sagt das Fenster es -- „NO AUDIO" ──────────────────
    //
    // Betreiber: „0.7 dB · NO LOCK", nichts bewegt sich -- kommt
    // ueberhaupt Ton an? Das geglaettete Mass steht bei Rauschen genauso
    // ruhig. Jetzt unterscheidet die Kapsel die beiden Faelle.
    void ohneTonSagtDasFensterNoAudio()
    {
        RadioModel radio;
        lautsprecher(radio);
        RttyDecoderApplet a(&radio);
        QCOMPARE(radio.addSlice(), 0);
        radio.setActiveSlice(0);
        radio.activeSlice()->setDspMode(DSPMode::DIGL);
        radio.audioEngine()->setFlexAudioSourceEnabled(0, true);

        const auto kapsel = [&a]() {
            for (QLabel* l : a.findChildren<QLabel*>()) {
                const QString t = l->text();
                if (t == QStringLiteral("NO AUDIO") || t == QStringLiteral("NO LOCK")
                    || t == QStringLiteral("LOCK")) { return t; }
            }
            return QString();
        };
        // Erst Ton -- solange er laeuft, kein „NO AUDIO".
        spieleFlexTon(radio.audioEngine(), 0, flexRtty(QStringLiteral("RYRYRY")), 0);
        QVERIFY2(kapsel() != QStringLiteral("NO AUDIO"), qPrintable(kapsel()));
        // Dann Stille: nach 1,5 s sagt es die Kapsel.
        QTRY_COMPARE_WITH_TIMEOUT(kapsel(), QStringLiteral("NO AUDIO"), 4000);
        // Und wieder Ton: die Statistik uebernimmt.
        spieleFlexTon(radio.audioEngine(), 0, flexRtty(QStringLiteral("RYRYRY")), 0);
        QTRY_VERIFY_WITH_TIMEOUT(kapsel() != QStringLiteral("NO AUDIO"), 1500);
    }
};

QTEST_MAIN(TstRttyFlexTon)
#include "tst_rtty_flex_ton.moc"
