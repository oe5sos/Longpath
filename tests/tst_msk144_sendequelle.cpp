// =================================================================
// tests/tst_msk144_sendequelle.cpp  (Longpath)
// =================================================================
//
// Die Sendequelle. Hier geht es um das eine, was MSK144 vom Senden
// her ausmacht: **der Rahmen wiederholt sich**.
//
// `Ft8TxSource` spielt eine Kurve von 12,6 s einmal ab und hört auf.
// Wer das für MSK144 übernimmt, sendet 72 ms und dann 14,9 s
// Stille — und die Gegenstation hört nichts, weil die Meteorspur
// irgendwann in diesen 14,9 s kommt.
//
// Die Prüffälle unten greifen darum **mitten in den Strom** und
// verlangen, dass dort ein ganzer Rahmen liegt. An jeder Stelle.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-05 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest>

#include <cmath>
#include <cstring>
#include <vector>

#include "core/Msk144Pack77.h"
#include "core/Msk144Tx.h"
#include "core/Ft8Rufzeichen.h"
#include "msk144_ldpc.h"

using Longpath::Ft8Rufzeichenspeicher;
using Longpath::Msk144Pack77;
using Longpath::Msk144TxSource;

namespace {

constexpr int kMicRate = 48000;

/// Proben je Rahmen in der Mikrofonrate: 864 bei 12 kHz → 3456 bei
/// 48 kHz.
constexpr int kRahmenMic = 3456;

} // namespace

class TstMsk144Sendequelle : public QObject
{
    Q_OBJECT

private slots:

    void init() { Ft8Rufzeichenspeicher::instanz().leeren(); }

    // ── Der Rahmen ────────────────────────────────────────────────

    void einRahmenWirdGebaut()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        Msk144TxSource tx(kMicRate);
        QVERIFY2(tx.vorbereiten(QStringLiteral("CQ OE5SOS JN78"), &ldpc),
                 "der Rahmen kam nicht");
        QCOMPARE(tx.text(), QStringLiteral("CQ OE5SOS JN78"));
        // 864 bei 12 kHz → 3456 bei 48 kHz, mit Umtaster-Toleranz.
        QVERIFY2(std::abs(tx.rahmenProbenMic() - kRahmenMic) < 64,
                 qPrintable(QStringLiteral("%1 Proben, erwartet ~%2")
                                .arg(tx.rahmenProbenMic()).arg(kRahmenMic)));
    }

    /// Ohne Nachrichtenschicht wird **nicht** gesendet. Ein Rahmen
    /// aus Nullen brächte Leistung auf die Antenne und übertrüge
    /// nichts.
    void ohneNachrichtenschichtWirdNichtGesendet()
    {
        Msk144TxSource tx(kMicRate);
        QVERIFY(!tx.vorbereiten(QStringLiteral("CQ OE5SOS JN78"), nullptr));
        QVERIFY(!tx.laeuft());
        QCOMPARE(tx.rahmenProbenMic(), 0);
    }

    void leererTextWirdNichtGesendet()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);
        Msk144TxSource tx(kMicRate);
        QVERIFY(!tx.vorbereiten(QString(), &ldpc));
        QVERIFY(!tx.vorbereiten(QStringLiteral("    "), &ldpc));
    }

    /// **Der 48-kHz-Rahmen ist derselbe wie der 12-kHz-Rahmen** --
    /// jede vierte Probe muss gleich sein.
    ///
    /// Das ist keine Spielerei, sondern der Beleg dafuer, dass die
    /// Erzeugung in der Mikrofonrate richtig ist. Gegen den Dekoder
    /// belegt ist der 12-kHz-Rahmen
    /// (`tst_msk144_sender.cpp`); der 48-kHz-Weg ist neu, und ohne
    /// diesen Fall waere er nur mit sich selbst einig.
    ///
    /// Dass es EXAKT aufgehen muss, folgt aus der Rechnung in
    /// `genmsk`: `dpha = twopi*f*dt` mit `dt = 1/rate`, und
    /// `nsps = 6*koef_srate`. Bei 48 kHz ist jeder Schritt ein
    /// Viertel so gross, und es gibt viermal so viele -- nach vier
    /// Schritten steht die Phase genau dort, wo sie bei 12 kHz nach
    /// einem steht.
    void derVierzigAchtKiloRahmenIstDerselbeWieBeiZwoelf()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        char nachricht[64] = {0};
        const char* text = "CQ OE5SOS JN78";
        memcpy(nachricht, text, strlen(text));
        for (size_t i = strlen(text); i < 50; ++i) { nachricht[i] = ' '; }

        // Bei 12 kHz: 864 Proben.
        int tone12[256] = {0};
        std::vector<int> iw12(4096, 0);
        char n12[64];
        memcpy(n12, nachricht, sizeof(n12));
        const int c12 = ldpc.genmsk(n12, 1.0, tone12, true, iw12.data(),
                                    12000.0, 1.0, 0, 0, false);
        QCOMPARE(c12, 864);

        // Bei 48 kHz: 3456 Proben.
        int tone48[256] = {0};
        std::vector<int> iw48(8192, 0);
        char n48[64];
        memcpy(n48, nachricht, sizeof(n48));
        const int c48 = ldpc.genmsk(n48, 1.0, tone48, true, iw48.data(),
                                    48000.0, 4.0, 0, 0, false);
        QCOMPARE(c48, 3456);

        // Und die Töne selbst müssen gleich sein -- sonst ist nicht
        // die Abtastung, sondern die Nachricht verschieden.
        for (int i = 0; i < 144; ++i) { QCOMPARE(tone48[i], tone12[i]); }

        // ── Jede vierte Probe, aber bei 4k+3, nicht bei 4k ────────
        //
        // Der erste Versuch verglich `iw48[4k]` mit `iw12[k]` und
        // fand eine Abweichung von 5 925 554 — also gar keine
        // Ähnlichkeit. Der Grund steht in `genmsk`:
        //
        //     pha = pha + dpha;          // ZUERST drehen
        //     t_iwave[k] = 8380000*sin(pha);
        //
        // Die erste geschriebene Probe hat also schon einen Schritt
        // hinter sich. Bei 12 kHz ist Probe k bei
        // `pha0 + (k+1)·dpha12`; bei 48 kHz ist Probe j bei
        // `pha0 + (j+1)·dpha48` mit `dpha48 = dpha12/4`. Gleich sind
        // sie, wenn `(j+1)/4 = k+1`, also **j = 4k+3**.
        //
        // Eine Zeile Vorzeichen-Arithmetik, und der Vergleich geht
        // von „gar nichts passt" auf „auf eins genau".
        int grossteAbweichung = 0;
        for (int k = 0; k < 864; ++k) {
            const size_t j = size_t(4 * k + 3);
            const int abw = std::abs(iw48[j] - iw12[size_t(k)]);
            grossteAbweichung = std::max(grossteAbweichung, abw);
        }
        QVERIFY2(grossteAbweichung <= 2,
                 qPrintable(QStringLiteral("groesste Abweichung %1 von "
                                           "8380000 -- dann rechnet der "
                                           "48-kHz-Weg etwas anderes")
                                .arg(grossteAbweichung)));
    }

    // ── Der Punkt, um den es geht ─────────────────────────────────

    /// **Der Rahmen wiederholt sich.** Über eine ganze Periode
    /// gelesen muss der Strom immer wieder derselbe Rahmen sein —
    /// und nicht Stille nach den ersten 72 ms.
    void derRahmenWiederholtSichUeberDieGanzePeriode()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        Msk144TxSource tx(kMicRate);
        QVERIFY(tx.vorbereiten(QStringLiteral("CQ OE5SOS JN78"), &ldpc));
        const int rahmen = tx.rahmenProbenMic();
        QVERIFY(rahmen > 0);

        tx.starten();   // eine ganze Periode
        QVERIFY(tx.laeuft());

        // 15 s in Häppchen von 1024, wie die Tonkarte zieht.
        const int gesamt = 15 * kMicRate;
        std::vector<float> strom;
        strom.reserve(size_t(gesamt));
        std::vector<float> block(1024);
        while (int(strom.size()) < gesamt) {
            const int got = tx.pullSamples(block.data(), 1024);
            QCOMPARE(got, 1024);
            for (int i = 0; i < 1024; ++i) { strom.push_back(block[size_t(i)]); }
        }

        // Jetzt an drei weit auseinanderliegenden Stellen nachsehen:
        // steht dort ein ganzer Rahmen?
        for (int rahmenNr : {0, 50, 150}) {
            const int ab = rahmenNr * rahmen;
            if (ab + rahmen > int(strom.size())) { continue; }
            double summe = 0.0;
            for (int i = 0; i < rahmen; ++i) {
                summe += double(strom[size_t(ab + i)])
                       * double(strom[size_t(ab + i)]);
            }
            const double rms = std::sqrt(summe / rahmen);
            QVERIFY2(rms > 0.05,
                     qPrintable(QStringLiteral("Rahmen %1 ist still "
                                               "(rms %2) -- dann hoert die "
                                               "Gegenstation nichts, wenn die "
                                               "Meteorspur dort kommt")
                                    .arg(rahmenNr).arg(rms, 0, 'f', 4)));
        }
    }

    /// Und zwar **Probe für Probe derselbe** Rahmen. Nicht nur
    /// „irgendwas lautes".
    void esIstProbeFuerProbeDerselbeRahmen()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        Msk144TxSource tx(kMicRate);
        QVERIFY(tx.vorbereiten(QStringLiteral("CQ OE5SOS JN78"), &ldpc));
        const int rahmen = tx.rahmenProbenMic();

        tx.starten(2000);   // zwei Sekunden reichen
        // Genau rahmenweise ziehen, damit die Grenzen aufgehen.
        std::vector<float> ersterRahmen(static_cast<size_t>(rahmen));
        QCOMPARE(tx.pullSamples(ersterRahmen.data(), rahmen), rahmen);

        for (int n = 1; n < 10; ++n) {
            std::vector<float> weiterer(static_cast<size_t>(rahmen));
            QCOMPARE(tx.pullSamples(weiterer.data(), rahmen), rahmen);
            for (int i = 0; i < rahmen; ++i) {
                QVERIFY2(weiterer[size_t(i)] == ersterRahmen[size_t(i)],
                         qPrintable(QStringLiteral("Rahmen %1, Probe %2 "
                                                   "weicht ab").arg(n).arg(i)));
            }
        }
    }

    /// **Die Gegenprobe.** Würde die Quelle wie FT8 nach einem
    /// Rahmen aufhören, wäre der Fall darüber rot. Hier wird
    /// gezeigt, dass sie das NICHT tut: nach einem Rahmen läuft sie
    /// noch.
    void nachEinemRahmenLaeuftSieNoch()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        Msk144TxSource tx(kMicRate);
        QVERIFY(tx.vorbereiten(QStringLiteral("CQ OE5SOS JN78"), &ldpc));
        const int rahmen = tx.rahmenProbenMic();

        tx.starten();
        std::vector<float> puffer(static_cast<size_t>(rahmen));
        tx.pullSamples(puffer.data(), rahmen);
        QVERIFY2(tx.laeuft(),
                 "nach einem Rahmen schon aus -- dann ist es FT8s Verhalten, "
                 "und MSK144 sendet 72 ms statt 15 s");
    }

    // ── Die Dauer ─────────────────────────────────────────────────

    /// Nach der Dauer hört sie auf und füllt still.
    void nachDerDauerIstStille()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        Msk144TxSource tx(kMicRate);
        QVERIFY(tx.vorbereiten(QStringLiteral("CQ OE5SOS JN78"), &ldpc));

        tx.starten(100);   // 100 ms = 4800 Proben bei 48 kHz
        std::vector<float> puffer(8192);
        const int got = tx.pullSamples(puffer.data(), 8192);
        QCOMPARE(got, 8192);
        QVERIFY2(!tx.laeuft(), "nach 100 ms noch am Senden");

        // Die letzten Proben müssen still sein.
        for (int i = 6000; i < 8192; ++i) {
            QCOMPARE(puffer[size_t(i)], 0.0f);
        }
        // Und die ersten nicht.
        double summe = 0.0;
        for (int i = 0; i < 4000; ++i) {
            summe += double(puffer[size_t(i)]) * double(puffer[size_t(i)]);
        }
        QVERIFY(std::sqrt(summe / 4000.0) > 0.05);
    }

    /// Abbrechen bricht ab, mitten im Rahmen.
    void abbrechenBrichtAb()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        Msk144TxSource tx(kMicRate);
        QVERIFY(tx.vorbereiten(QStringLiteral("CQ OE5SOS JN78"), &ldpc));
        tx.starten();
        std::vector<float> puffer(512);
        tx.pullSamples(puffer.data(), 512);
        QVERIFY(tx.laeuft());

        tx.abbrechen();
        QVERIFY(!tx.laeuft());

        const int got = tx.pullSamples(puffer.data(), 512);
        QCOMPARE(got, 512);
        for (int i = 0; i < 512; ++i) { QCOMPARE(puffer[size_t(i)], 0.0f); }
    }

    /// Vor dem Starten ist es still — nicht Zufallsspeicher.
    void vorDemStartenIstStille()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        Msk144TxSource tx(kMicRate);
        QVERIFY(tx.vorbereiten(QStringLiteral("CQ OE5SOS JN78"), &ldpc));
        QVERIFY(!tx.laeuft());

        std::vector<float> puffer(512, 7.0f);
        QCOMPARE(tx.pullSamples(puffer.data(), 512), 512);
        for (int i = 0; i < 512; ++i) { QCOMPARE(puffer[size_t(i)], 0.0f); }
    }

    /// `starten()` ohne vorbereiteten Rahmen tut nichts — statt
    /// Stille zu senden und den Sender dabei getastet zu halten.
    void startenOhneRahmenTutNichts()
    {
        Msk144TxSource tx(kMicRate);
        tx.starten();
        QVERIFY(!tx.laeuft());
    }

    /// Ein neues `vorbereiten` während des Sendens hört zuerst auf.
    /// Sonst liest der Tonfaden mitten im Austausch aus dem alten
    /// Feld.
    void einNeuesVorbereitenHoertZuerstAuf()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        Msk144TxSource tx(kMicRate);
        QVERIFY(tx.vorbereiten(QStringLiteral("CQ OE5SOS JN78"), &ldpc));
        tx.starten();
        QVERIFY(tx.laeuft());

        QVERIFY(tx.vorbereiten(QStringLiteral("OE3ABC OE5SOS -12"), &ldpc));
        QVERIFY2(!tx.laeuft(),
                 "nach dem Umbau noch am Senden -- der Tonfaden koennte "
                 "mitten im Austausch im alten Feld gelesen haben");
        QCOMPARE(tx.text(), QStringLiteral("OE3ABC OE5SOS -12"));
    }

    void nullzeigerUndNullframesStuerzenNicht()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);
        Msk144TxSource tx(kMicRate);
        QVERIFY(tx.vorbereiten(QStringLiteral("CQ OE5SOS JN78"), &ldpc));
        tx.starten();
        QCOMPARE(tx.pullSamples(nullptr, 512), 0);
        std::vector<float> p(16);
        QCOMPARE(tx.pullSamples(p.data(), 0), 0);
        QCOMPARE(tx.pullSamples(p.data(), -4), 0);
    }
};

QTEST_APPLESS_MAIN(TstMsk144Sendequelle)
#include "tst_msk144_sendequelle.moc"
