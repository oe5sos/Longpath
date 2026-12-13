// no-port-check: Longpath-original test.
// =================================================================
// tests/tst_audio_chain.cpp  (Longpath)
// =================================================================
// Audio Chain (2026-12-13): ohne Sendekanal „Not available", in Ruhe
// „Idle", ein geschlossener Kanal gibt keine Zahlen vor; das Fenster
// zeigt sechs Stufen in der Reihenfolge der TXA-Kette.
//
// Modification history (Longpath):
//   2026-12-13 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest>

#include "core/AudioChain.h"
#include "core/TxChannel.h"
#include "gui/AudioChainFenster.h"

using namespace Longpath;

class TstAudioChain : public QObject {
    Q_OBJECT
private slots:
    void reihenfolge()
    {
        QCOMPARE(AudioChainStand::namen(),
                 (QStringList{"Microphone", "EQ", "Leveler", "CFC", "Compressor", "ALC"}));
    }

    void ohneKanal()
    {
        const AudioChainStand s = AudioChainStand::lies(static_cast<const TxChannel*>(nullptr), true);
        QCOMPARE(s.lage, AudioChainStand::Lage::KeinKanal);
        QCOMPARE(s.text(0), QStringLiteral("\u2014"));
    }

    void ruheUndGeschlossenerKanal()
    {
        TxChannel tx(1);
        AudioChainStand s = AudioChainStand::lies(&tx, false);
        QCOMPARE(s.lage, AudioChainStand::Lage::Ruhe);
        QCOMPARE(s.text(3), QStringLiteral("Idle"));
        // Kanal nicht offen: keine erfundene Zahl, kein „Bypassed".
        s = AudioChainStand::lies(&tx, true);
        for (int i = 0; i < AudioChainStand::kStufen; ++i) {
            QCOMPARE(s.text(i), QStringLiteral("—"));
        }
    }

    void textFormen()
    {
        AudioChainStand s;
        s.lage = AudioChainStand::Lage::Sendet;
        s.db = {-12.34, 0.4, -3.0, -1.0, -2.0, -0.5};
        s.aus[2] = true;
        QCOMPARE(s.text(0), QStringLiteral("-12.3 dBFS"));
        QCOMPARE(s.text(1), QStringLiteral("0.4 dBFS  OVER"));
        QCOMPARE(s.text(2), QStringLiteral("Bypassed"));
    }

    // Flex (2026-12-13): Mikrofon, Compressor und ALC aus der Maschine,
    // EQ/Leveler/CFC meldet sie nicht; in Ruhe „Idle".
    void flex()
    {
        AudioChainStand s = AudioChainStand::ausFlex(true, -9.7, 17.72, std::nullopt);
        QCOMPARE(s.text(0), QStringLiteral("-9.7 dBFS"));
        QCOMPARE(s.text(1), QStringLiteral("not reported by the radio"));
        QCOMPARE(s.text(3), QStringLiteral("not reported by the radio"));
        // COMPPEAK ist die Kompression (am Geraet 17,719), kein Pegel, nie OVER.
        QCOMPARE(s.text(4), QStringLiteral("17.7 dB compression"));
        QVERIFY(!s.ueber(4));
        // Am 2026-12-13 gemessen: MICPEAK 1,648 dBFS.
        s.db[0] = 1.648;
        QCOMPARE(s.text(0), QStringLiteral("1.6 dBFS  OVER"));
        QVERIFY(s.ueber(0));
        QCOMPARE(s.text(5), QStringLiteral("\u2014"));
        s = AudioChainStand::ausFlex(false, -9.7, -4.2, 0.0);
        QCOMPARE(s.text(0), QStringLiteral("Idle"));
        QCOMPARE(s.text(2), QStringLiteral("not reported by the radio"));
    }

    void fenster()
    {
        AudioChainFenster f(nullptr);
        const QStringList z = f.zeilenForTest();
        QCOMPARE(z.size(), 6);
        QCOMPARE(z.value(0), QStringLiteral("\u2014"));
    }
};

QTEST_MAIN(TstAudioChain)
#include "tst_audio_chain.moc"
