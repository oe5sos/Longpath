// Die Vorschlaege nach der Stimmpruefung: kleine Abwandlungen der
// eigenen Kette, nur wenn die Aufnahme dafuer spricht.

#include <QtTest>
#include <QPushButton>
#include <QLabel>

#include <cmath>
#include <vector>

#include "core/AppSettings.h"
#include "core/VoiceAnalyzer.h"
#include "core/strip/StripChain.h"
#include "core/strip/StripSettings.h"
#include "core/strip/VoiceVariants.h"
#include "gui/applets/StripWindow.h"
#include "gui/applets/TxVoiceCheckDialog.h"
#include "models/RadioModel.h"

using namespace Longpath;
using VoiceVariants::Kind;

namespace {

VoiceAnalysis aufnahme()
{
    VoiceAnalysis a;
    a.valid = true;
    a.speechDbFs = -30.0;
    a.noiseFloorDbFs = -49.0;       // nur 19 dB Abstand
    a.sibilanceDb = -2.0;
    a.bandDb[2] = 0.0;              // basslastig
    return a;
}

bool hat(const QVector<VoiceVariants::Variant>& v, Kind k)
{
    for (const auto& x : v) { if (x.kind == k) { return true; } }
    return false;
}

} // namespace

class TstStimmVarianten : public QObject
{
    Q_OBJECT
private slots:

    void nur_was_passt_wird_angeboten()
    {
        StripChain c;
        c.prepare(48000.0);
        c.setInputAuto(true);
        c.limiter().setEnabled(true);
        c.limiter().setOutputTrimDb(0.0f);
        c.reverb().setEnabled(false);
        VoiceAnalysis leise;
        leise.valid = true;
        leise.speechDbFs = -15.0;
        leise.noiseFloorDbFs = -70.0;
        leise.sibilanceDb = -20.0;
        leise.bandDb.fill(-20.0);
        QVERIFY(VoiceVariants::propose(leise, c).isEmpty());

        c.setInputAuto(false);
        c.reverb().setEnabled(true);
        const auto v = VoiceVariants::propose(leise, c);
        QVERIFY(hat(v, Kind::Louder));
        QVERIFY(hat(v, Kind::Clearer));
        QVERIFY(!hat(v, Kind::Calmer));
    }

    void eine_variante_laesst_den_rest_stehen()
    {
        StripChain c;
        c.prepare(48000.0);
        c.comp().setEnabled(true);
        c.comp().setThresholdDb(-23.0f);
        c.reverb().setEnabled(true);
        c.eq().setEnabled(false);
        c.eq().setActiveBandCount(5);
        VoiceVariants::apply(Kind::Clearer, aufnahme(), c);
        QVERIFY(!c.reverb().isEnabled());
        QCOMPARE(c.comp().thresholdDb(), -23.0f);
        // Der Entzerrer war aus: nur die zwei neuen Baender zaehlen.
        QVERIFY(c.eq().isEnabled());
        QCOMPARE(c.eq().activeBandCount(), 2);
    }

    void ein_knackser_sperrt_nichts()
    {
        VoiceAnalysis a = aufnahme();
        a.clippedSamples = 2;
        QVERIFY(!a.clippedTooMuch());
        a.clippedSamples = 500;
        QVERIFY(a.clippedTooMuch());
    }

    void knoepfe_und_uebernehmen()
    {
        AppSettings::instance().setValue(
            QStringLiteral("ChannelStrip/Enabled"), QStringLiteral("True"));
        RadioModel radio;
        QVERIFY(radio.stripChain() != nullptr);
        StripChain* c = radio.stripChain();
        c->reverb().setEnabled(true);
        c->setInputAuto(false);

        StripWindow fenster(&radio);
        StripSettings::save(*c);
        auto* dlg = fenster.findChild<TxVoiceCheckDialog*>();
        QVERIFY(dlg != nullptr);

        // Eine Aufnahme einlegen, wie sie das Mikrofon liefern wuerde.
        dlg->m_recorder.setSampleRate(48000);
        dlg->m_recorder.start();
        std::vector<float> ton(48000 * 4);
        for (size_t i = 0; i < ton.size(); ++i) {
            const bool spricht = (i / 24000) % 2 == 0;
            ton[i] = float((spricht ? 0.1 : 0.002)
                           * std::sin(2.0 * M_PI * 180.0 * double(i) / 48000.0));
        }
        dlg->m_recorder.feed(ton.data(), int(ton.size()));
        dlg->m_recorder.stop();
        dlg->m_result = aufnahme();
        dlg->m_haveResult = true;
        dlg->refreshSuggestions();

        auto* nimm = dlg->findChild<QPushButton*>(
            QStringLiteral("vorschlagNehmen%1").arg(int(Kind::Clearer)));
        QVERIFY(nimm != nullptr);
        QVERIFY(dlg->findChild<QPushButton*>(
            QStringLiteral("vorschlagEigen")) != nullptr);

        const QByteArray bild = qgetenv("VARIANTEN_BILD");
        if (!bild.isEmpty()) {
            dlg->resize(1000, 620);
            dlg->grab().save(QString::fromLocal8Bit(bild));
        }

        nimm->click();
        QVERIFY(!c->reverb().isEnabled());
        QVERIFY(StripSettings::userPresetNames().size() >= 1);
    }
};

QTEST_MAIN(TstStimmVarianten)
#include "tst_stimm_varianten.moc"
