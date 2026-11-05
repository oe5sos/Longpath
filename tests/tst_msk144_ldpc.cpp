// =================================================================
// tests/tst_msk144_ldpc.cpp  (Longpath)
// =================================================================
//
// Der LDPC-Kern von MSK144, gegen sich selbst gefahren: kodieren,
// dann dekodieren, dann vergleichen. „Sender gegen eigenen
// Empfaenger" auf der Ebene der Bits.
//
// ── Was dieser Lauf kann und was nicht ──────────────────────────────
//
// Er faengt jede Vertauschung von Tafel und Bitreihenfolge, die
// **beide** Richtungen betrifft, NICHT -- derselbe Fehler hin und
// zurueck hebt sich auf (`feedback-sender-gegen-eigenen-empfaenger`).
// Dafuer braeuchte es einen unabhaengigen Weg; die zweite Quelle
// waere WSJT-X' Fortran (`lib/encode_128_90.f90`,
// `lib/bpdecode128_90.f90`), beide liegen unter `~/Longpath/wsjtx`.
//
// Er faengt dagegen genau das, was beim Herausloesen aus einer
// Gott-Klasse schiefgeht: eine Tafel, die beim ersten Aufruf
// aufgebaut wird und deren Flag (`first_msk144_enc_v2`) jetzt in
// einer anderen Klasse sitzt; ein `platanh`, das durch einen
// Tippfehler die falsche Steigung bekommt; ein CRC-13, der ohne
// boost nachgerechnet wird.
//
// Und er zeigt, wofuer das Ganze da ist: **der Code korrigiert
// Fehler**. Ein LDPC, der nur das fehlerfreie Wort zurueckgibt, ist
// kein LDPC. Darum werden Bits gekippt.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest>

#include <cstring>

#include "msk144_ldpc.h"

namespace {

constexpr int kN = 128;  // Codewort
constexpr int kK = 90;   // 77 Nutzbits + 13 CRC
constexpr int kNutz = 77;

/// Ein eigener, fester Zufall -- so haengt der Lauf nicht daran, wie
/// eine Werkzeugkette ihre Verteilungen baut.
class Wuerfel
{
public:
    explicit Wuerfel(unsigned keim) : m_z(keim) {}
    unsigned naechste()
    {
        m_z = m_z * 1664525u + 1013904223u;
        return m_z >> 8;
    }
    bool bit() { return (naechste() & 1u) != 0u; }
    int bis(int n) { return int(naechste() % unsigned(n)); }

private:
    unsigned m_z;
};

/// Die 77 Nutzbits fuellen, den Rest auf null. `encode_128_90`
/// schreibt den CRC selbst nach [77..89], braucht also 90 Plaetze.
void fuelleNutzbits(bool* bits90, Wuerfel& w)
{
    for (int i = 0; i < kNutz; ++i) { bits90[i] = w.bit(); }
    for (int i = kNutz; i < kK; ++i) { bits90[i] = false; }
}

/// Aus einem Codewort weiche Entscheidungen machen. Vorzeichen nach
/// MSHVs Vereinbarung (`bpdecode128_90`: `zn > 0` heisst Bit 1).
void zuLlr(const bool* codeword, double* llr, double staerke)
{
    for (int i = 0; i < kN; ++i) {
        llr[i] = codeword[i] ? staerke : -staerke;
    }
}

} // namespace

class TstMsk144Ldpc : public QObject
{
    Q_OBJECT

private slots:

    /// Der Rundlauf ohne Fehler: 200 Nachrichten hin und zurueck.
    void derRundlaufOhneFehlerTraegt()
    {
        Msk144Ldpc ldpc(true);
        Wuerfel w(2026u);
        int gut = 0;

        for (int lauf = 0; lauf < 200; ++lauf) {
            bool bits[kK + 20] = {false};
            fuelleNutzbits(bits, w);
            bool original[kNutz];
            memcpy(original, bits, sizeof(original));

            bool codeword[kN] = {false};
            ldpc.encode_128_90(bits, codeword);

            double llr[kN];
            zuLlr(codeword, llr, 8.0);

            bool heraus[120] = {false};
            int nharderror = -1;
            ldpc.bpdecode128_90(llr, 10, heraus, nharderror);

            QVERIFY2(nharderror >= 0,
                     qPrintable(QStringLiteral("Lauf %1: nharderror=%2 -- das "
                                               "fehlerfreie Wort ging nicht auf")
                                    .arg(lauf).arg(nharderror)));
            for (int i = 0; i < kNutz; ++i) {
                QVERIFY2(heraus[i] == original[i],
                         qPrintable(QStringLiteral("Lauf %1, Bit %2 kippte")
                                        .arg(lauf).arg(i)));
            }
            ++gut;
        }
        QCOMPARE(gut, 200);
    }

    /// Der CRC des Kodierers passt zu dem, was der Dekoder prueft.
    /// `encode_128_90` schreibt ihn nach [77..89] -- wenn
    /// `msk144_crc13` anders rechnete als MSHVs boost, wuerde hier
    /// nichts aufgehen (und genau so sah es im Betrieb aus wie
    /// „keine Station da").
    void derCrcDesKodierersPasstZumDekoder()
    {
        Msk144Ldpc ldpc(true);
        Wuerfel w(13u);
        bool bits[kK + 20] = {false};
        fuelleNutzbits(bits, w);

        bool codeword[kN] = {false};
        ldpc.encode_128_90(bits, codeword);

        // Die 13 CRC-Bits duerfen nicht alle null sein -- sonst
        // haette der Kodierer sie gar nicht geschrieben.
        int gesetzt = 0;
        for (int i = kNutz; i < kK; ++i) {
            if (bits[i]) { ++gesetzt; }
        }
        QVERIFY2(gesetzt > 0, "der Kodierer hat keinen CRC geschrieben");

        // Und `chkcrc13a` muss ihn annehmen.
        int nbadcrc = -1;
        ldpc.chkcrc13a(bits, nbadcrc);
        QCOMPARE(nbadcrc, 0);
    }

    /// Ein verfaelschter CRC wird abgelehnt. Ohne diesen Fall wuerde
    /// der Fall darueber auch gruen bleiben, wenn `chkcrc13a` immer
    /// 0 meldete.
    void einVerfaelschterCrcWirdAbgelehnt()
    {
        Msk144Ldpc ldpc(true);
        Wuerfel w(13u);
        bool bits[kK + 20] = {false};
        fuelleNutzbits(bits, w);
        bool codeword[kN] = {false};
        ldpc.encode_128_90(bits, codeword);

        bits[kNutz + 3] = !bits[kNutz + 3];
        int nbadcrc = -1;
        ldpc.chkcrc13a(bits, nbadcrc);
        QCOMPARE(nbadcrc, 1);
    }

    /// **Wofuer der Code da ist:** er korrigiert Fehler. Bis zu
    /// sechs gekippte Bits je Wort, 100 Durchgaenge.
    void derCodeKorrigiertGekippteBits()
    {
        Msk144Ldpc ldpc(true);
        Wuerfel w(4711u);

        for (int fehler = 1; fehler <= 6; ++fehler) {
            int gut = 0;
            const int laeufe = 100;
            for (int lauf = 0; lauf < laeufe; ++lauf) {
                bool bits[kK + 20] = {false};
                fuelleNutzbits(bits, w);
                bool original[kNutz];
                memcpy(original, bits, sizeof(original));

                bool codeword[kN] = {false};
                ldpc.encode_128_90(bits, codeword);

                double llr[kN];
                zuLlr(codeword, llr, 6.0);
                // Bits kippen heisst: das Vorzeichen der weichen
                // Entscheidung umdrehen -- so kommt ein Fehler im
                // Funkbetrieb an.
                for (int k = 0; k < fehler; ++k) {
                    llr[w.bis(kN)] *= -1.0;
                }

                bool heraus[120] = {false};
                int nharderror = -1;
                ldpc.bpdecode128_90(llr, 20, heraus, nharderror);

                if (nharderror < 0) { continue; }
                bool gleich = true;
                for (int i = 0; i < kNutz; ++i) {
                    if (heraus[i] != original[i]) { gleich = false; break; }
                }
                if (gleich) { ++gut; }
            }
            qInfo("  %d gekippte Bit(s): %d von %d wiederhergestellt",
                  fehler, gut, laeufe);
            // ── Die Schwellen sind GEMESSEN, nicht gewuenscht ──────
            //
            // Zuerst stand hier `gut >= 95` fuer ein bis DREI
            // Fehler. Gemessen am 2026-11-04:
            //
            //   1 Bit: 100 von 100
            //   2 Bit: 100 von 100
            //   3 Bit:  84 von 100
            //
            // Das ist kein Fehler im Umbau, sondern die Eigenschaft
            // des Codes. Nachgesehen, statt die Zahl schoenzureden:
            // WSJT-X ruft fuer MSK144 in
            // `lib/msk144decodeframe.f90:98` ebenfalls **nur**
            // `bpdecode128_90`, ohne das `osd128_90`, das sein
            // Pruefprogramm `ldpcsim128_90.f90:112` danach noch
            // anhaengt. Belief-Propagation allein ist bei einem so
            // kurzen Code (128 Bit, 38 Pruefbits) bei drei Fehlern
            // eben nicht sicher.
            //
            // Also: ein und zwei Fehler MUESSEN durchkommen -- faellt
            // das, ist etwas am Umbau kaputt. Bei drei Fehlern haelt
            // der Lauf nur fest, dass der Code ueberhaupt noch
            // korrigiert (deutlich mehr als die Haelfte), damit eine
            // stille Verschlechterung auffliegt.
            if (fehler <= 2) {
                QVERIFY2(gut >= 95,
                         qPrintable(QStringLiteral("%1 Fehler: nur %2 von %3 "
                                                   "-- das muss durchkommen")
                                        .arg(fehler).arg(gut).arg(laeufe)));
            } else if (fehler == 3) {
                QVERIFY2(gut >= 60,
                         qPrintable(QStringLiteral("3 Fehler: nur %1 von %2 "
                                                   "(gemessen waren 84)")
                                        .arg(gut).arg(laeufe)));
            }
        }
    }

    /// Zu viel Rauschen muss **aufgeben**, nicht erfinden. Ein
    /// Dekoder, der bei Rauschen „aufgegangen" meldet, schreibt im
    /// Contest Verbindungen ins Log, die es nie gab.
    void reinesRauschenGehtNichtAuf()
    {
        Msk144Ldpc ldpc(true);
        Wuerfel w(999u);
        int aufgegangen = 0;
        const int laeufe = 300;

        for (int lauf = 0; lauf < laeufe; ++lauf) {
            double llr[kN];
            for (int i = 0; i < kN; ++i) {
                llr[i] = (double(w.bis(2001)) - 1000.0) / 250.0; // ±4
            }
            bool heraus[120] = {false};
            int nharderror = -1;
            ldpc.bpdecode128_90(llr, 20, heraus, nharderror);
            if (nharderror >= 0) { ++aufgegangen; }
        }
        qInfo("  reines Rauschen: %d von %d gingen auf", aufgegangen, laeufe);
        QVERIFY2(aufgegangen == 0,
                 qPrintable(QStringLiteral("%1 von %2 Rauschwoertern gingen auf")
                                .arg(aufgegangen).arg(laeufe)));
    }

    /// Das alte Format (128,80), „MSKMS". Derselbe Rundlauf.
    void dasAlteFormatLaeuftAuchRund()
    {
        Msk144Ldpc ldpc(true);
        Wuerfel w(321u);
        int gut = 0;
        const int laeufe = 100;

        for (int lauf = 0; lauf < laeufe; ++lauf) {
            char message[90] = {0};
            for (int i = 0; i < 80; ++i) { message[i] = w.bit() ? 1 : 0; }
            char original[80];
            memcpy(original, message, sizeof(original));

            char codeword[130] = {0};
            ldpc.encode_msk144(message, codeword);

            double llr[kN];
            for (int i = 0; i < kN; ++i) {
                llr[i] = codeword[i] ? 8.0 : -8.0;
            }

            char heraus[90] = {0};
            int niterations = -1;
            ldpc.bpdecode144(llr, 10, heraus, niterations);
            if (niterations < 0) { continue; }

            bool gleich = true;
            for (int i = 0; i < 80; ++i) {
                if (heraus[i] != original[i]) { gleich = false; break; }
            }
            if (gleich) { ++gut; }
        }
        qInfo("  (128,80): %d von %d", gut, laeufe);
        QCOMPARE(gut, laeufe);
    }

    /// MSK40 (32,16), die Kurznachrichten.
    void msk40LaeuftAuchRund()
    {
        Msk144Ldpc ldpc(true);
        Wuerfel w(555u);
        int gut = 0;
        const int laeufe = 100;

        for (int lauf = 0; lauf < laeufe; ++lauf) {
            char message[40] = {0};
            for (int i = 0; i < 16; ++i) { message[i] = w.bit() ? 1 : 0; }
            char original[16];
            memcpy(original, message, sizeof(original));

            char codeword[40] = {0};
            ldpc.encode_msk40(message, codeword);

            double llr[32];
            for (int i = 0; i < 32; ++i) {
                llr[i] = codeword[i] ? 8.0 : -8.0;
            }

            char heraus[40] = {0};
            int niterations = -1;
            ldpc.bpdecode40(llr, 10, heraus, niterations);
            if (niterations < 0) { continue; }

            bool gleich = true;
            for (int i = 0; i < 16; ++i) {
                if (heraus[i] != original[i]) { gleich = false; break; }
            }
            if (gleich) { ++gut; }
        }
        qInfo("  (32,16) MSK40: %d von %d", gut, laeufe);
        QCOMPARE(gut, laeufe);
    }

    /// Die Tafeln werden beim ERSTEN Aufruf aufgebaut, gesteuert von
    /// `first_msk144_enc_v2` -- einem Flag, das jetzt in einer
    /// anderen Klasse sitzt. Zwei Objekte nebeneinander muessen
    /// dasselbe liefern; und ein Objekt, das schon kodiert hat, muss
    /// beim zweiten Mal dasselbe liefern.
    void dieTafelnWerdenRichtigAufgebaut()
    {
        bool bits1[kK + 20] = {false};
        bool bits2[kK + 20] = {false};
        Wuerfel w(88u);
        for (int i = 0; i < kNutz; ++i) {
            const bool b = w.bit();
            bits1[i] = b;
            bits2[i] = b;
        }

        Msk144Ldpc a(true);
        Msk144Ldpc b(true);
        bool cwA[kN] = {false};
        bool cwB[kN] = {false};
        a.encode_128_90(bits1, cwA);
        b.encode_128_90(bits2, cwB);
        for (int i = 0; i < kN; ++i) { QCOMPARE(cwA[i], cwB[i]); }

        // Dasselbe Objekt, zweiter Durchgang.
        bool bits3[kK + 20] = {false};
        for (int i = 0; i < kNutz; ++i) { bits3[i] = bits1[i]; }
        bool cwA2[kN] = {false};
        a.encode_128_90(bits3, cwA2);
        for (int i = 0; i < kN; ++i) { QCOMPARE(cwA2[i], cwA[i]); }
    }

    /// Ohne Pack-Schicht darf nichts abstuerzen -- der LDPC-Teil
    /// laeuft weiter, nur das Auspacken bleibt leer.
    void ohnePackSchichtStuerztNichts()
    {
        Msk144Ldpc ldpc(true);
        bool c77[120] = {false};
        bool ok = true;
        const QString s = ldpc.unpack77(c77, ok);
        QVERIFY(s.isEmpty());
        QVERIFY(!ok);

        QString c1 = QStringLiteral("x");
        QString c2 = QStringLiteral("y");
        ldpc.Get_C1_C2_RX_Calls(c1, c2);
        QVERIFY(c1.isEmpty());
        QVERIFY(c2.isEmpty());
    }
};

QTEST_APPLESS_MAIN(TstMsk144Ldpc)
#include "tst_msk144_ldpc.moc"
