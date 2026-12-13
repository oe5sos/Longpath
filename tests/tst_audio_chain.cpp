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
        QCOMPARE(s.text(0), QStringLiteral("Not available on this radio"));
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

    void fenster()
    {
        AudioChainFenster f(nullptr);
        const QStringList z = f.zeilenForTest();
        QCOMPARE(z.size(), 6);
        QCOMPARE(z.value(0), QStringLiteral("Not available on this radio"));
    }
};

QTEST_MAIN(TstAudioChain)
#include "tst_audio_chain.moc"
