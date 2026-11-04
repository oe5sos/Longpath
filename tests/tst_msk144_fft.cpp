// =================================================================
// tests/tst_msk144_fft.cpp  (Longpath)
// =================================================================
//
// Die FFT, die MSK144 braucht -- und die eine Eigenschaft, die man
// still falsch machen kann: **sie skaliert nicht**.
//
// Hin- und Rueckweg hintereinander ergeben N·x, nicht x. Wer hier
// durch N teilt, weil es "richtiger" aussieht, macht jeden Pegel im
// Dekoder um den Faktor N falsch. Und das sieht nicht wie ein Fehler
// aus, sondern wie ein zu leises Signal -- also wie Funkwetter.
// Darum steht es hier als eigener Fall.
//
// Die Erwartungswerte sind nicht aus MSHV abgeschrieben, sondern aus
// der Vereinbarung gerechnet, die msk144_fft.h als Tabelle festhaelt:
// `isign == -1` ist FFTW_FORWARD, also exp(-2πi·k·n/N), ohne Faktor.
// Fuer die drei Faelle, bei denen das von Hand nachrechenbar ist
// (Gleichanteil, eine einzelne Schwingung, ein einzelner Impuls),
// steht die geschlossene Formel im Fall selbst.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest>

#include <cmath>
#include <vector>

#include "msk144_fft.h"

namespace {

constexpr double kEps = 1e-9;

void pruefeNah(const mshv_cdouble& ist, const mshv_cdouble& soll,
               const char* wo, double eps = kEps)
{
    const double d = std::abs(ist - soll);
    if (d > eps) {
        qWarning("%s: ist (%.12g, %.12g), soll (%.12g, %.12g), Abstand %.3g",
                 wo, ist.real(), ist.imag(), soll.real(), soll.imag(), d);
    }
    QVERIFY2(d <= eps, wo);
}

} // namespace

class TstMsk144Fft : public QObject
{
    Q_OBJECT

private slots:

    // ── Der Fall, um den es geht ────────────────────────────────────

    /// Hin und zurueck ergibt N·x. NICHT x.
    void hinUndZurueckGibtNfachesZurueck()
    {
        Msk144Fft fft;
        const int n = 64;
        std::vector<mshv_cdouble> x(n);
        for (int i = 0; i < n; ++i) {
            // Etwas ohne Symmetrie, damit ein vertauschtes Vorzeichen
            // im Imaginaerteil nicht durchfaellt.
            x[size_t(i)] = mshv_cdouble(0.3 * i - 2.0, 1.7 - 0.11 * i * i);
        }
        const std::vector<mshv_cdouble> original = x;

        fft.four2a_c2c(x.data(), n, -1, 1);
        fft.four2a_c2c(x.data(), n, +1, 1);

        for (int i = 0; i < n; ++i) {
            pruefeNah(x[size_t(i)], double(n) * original[size_t(i)],
                      "Rundlauf muss N·x ergeben", 1e-8);
        }
    }

    /// Und ausdruecklich: er ergibt NICHT x. Der Fall darueber allein
    /// wuerde auch gruen bleiben, wenn jemand spaeter beide Richtungen
    /// durch sqrt(N) teilt.
    void derRundlaufGibtEbenNichtDasOriginal()
    {
        Msk144Fft fft;
        const int n = 32;
        std::vector<mshv_cdouble> x(n, mshv_cdouble(0.0, 0.0));
        x[0] = mshv_cdouble(1.0, 0.0);

        fft.four2a_c2c(x.data(), n, -1, 1);
        fft.four2a_c2c(x.data(), n, +1, 1);

        QVERIFY(std::abs(x[0] - mshv_cdouble(1.0, 0.0)) > 1.0);
        pruefeNah(x[0], mshv_cdouble(double(n), 0.0), "Impuls wird N");
    }

    // ── Die drei von Hand nachrechenbaren Faelle ────────────────────

    /// Gleichanteil: x[n] = 1 fuer alle n. Dann ist X[0] = N und
    /// X[k] = 0 sonst.
    void gleichanteilLandetGanzInBinNull()
    {
        Msk144Fft fft;
        const int n = 16;
        std::vector<mshv_cdouble> x(n, mshv_cdouble(1.0, 0.0));

        fft.four2a_c2c(x.data(), n, -1, 1);

        pruefeNah(x[0], mshv_cdouble(double(n), 0.0), "X[0] = N");
        for (int k = 1; k < n; ++k) {
            pruefeNah(x[size_t(k)], mshv_cdouble(0.0, 0.0),
                      "X[k] = 0 fuer k != 0");
        }
    }

    /// Ein einzelner Impuls am Anfang: X[k] = 1 fuer alle k.
    void einImpulsWirdEineGeradeLinie()
    {
        Msk144Fft fft;
        const int n = 16;
        std::vector<mshv_cdouble> x(n, mshv_cdouble(0.0, 0.0));
        x[0] = mshv_cdouble(1.0, 0.0);

        fft.four2a_c2c(x.data(), n, -1, 1);

        for (int k = 0; k < n; ++k) {
            pruefeNah(x[size_t(k)], mshv_cdouble(1.0, 0.0),
                      "X[k] = 1 fuer alle k");
        }
    }

    /// Eine einzelne Schwingung exp(+2πi·m·n/N) landet beim Hinweg
    /// (exp(-2πi·k·n/N)) genau in Bin m, mit Betrag N.
    void eineSchwingungLandetInIhremBin()
    {
        Msk144Fft fft;
        const int n = 64;
        const int m = 5;
        std::vector<mshv_cdouble> x(n);
        for (int i = 0; i < n; ++i) {
            const double ph = 2.0 * M_PI * double(m) * double(i) / double(n);
            x[size_t(i)] = mshv_cdouble(std::cos(ph), std::sin(ph));
        }

        fft.four2a_c2c(x.data(), n, -1, 1);

        pruefeNah(x[size_t(m)], mshv_cdouble(double(n), 0.0),
                  "X[m] = N", 1e-8);
        for (int k = 0; k < n; ++k) {
            if (k == m) { continue; }
            pruefeNah(x[size_t(k)], mshv_cdouble(0.0, 0.0),
                      "nur Bin m traegt", 1e-8);
        }
    }

    /// Das Vorzeichen des Drehsinns ist die haeufigste stille
    /// Verwechslung. exp(+2πi·m·n/N) muss beim RUECKweg in Bin
    /// (N-m) landen, nicht in m.
    void derDrehsinnIstNichtVertauscht()
    {
        Msk144Fft fft;
        const int n = 64;
        const int m = 5;
        std::vector<mshv_cdouble> x(n);
        for (int i = 0; i < n; ++i) {
            const double ph = 2.0 * M_PI * double(m) * double(i) / double(n);
            x[size_t(i)] = mshv_cdouble(std::cos(ph), std::sin(ph));
        }

        fft.four2a_c2c(x.data(), n, +1, 1);

        pruefeNah(x[size_t(n - m)], mshv_cdouble(double(n), 0.0),
                  "Rueckweg legt sie nach N-m", 1e-8);
        pruefeNah(x[size_t(m)], mshv_cdouble(0.0, 0.0),
                  "und gerade NICHT nach m", 1e-8);
    }

    // ── Linearitaet, weil der Dekoder darauf baut ──────────────────

    void dieFftIstLinear()
    {
        Msk144Fft fft;
        const int n = 32;
        std::vector<mshv_cdouble> a(n), b(n), ab(n);
        for (int i = 0; i < n; ++i) {
            a[size_t(i)] = mshv_cdouble(std::sin(0.3 * i), std::cos(0.7 * i));
            b[size_t(i)] = mshv_cdouble(0.5 - 0.02 * i, 0.1 * i);
            ab[size_t(i)] = a[size_t(i)] + 3.0 * b[size_t(i)];
        }

        fft.four2a_c2c(a.data(), n, -1, 1);
        fft.four2a_c2c(b.data(), n, -1, 1);
        fft.four2a_c2c(ab.data(), n, -1, 1);

        for (int k = 0; k < n; ++k) {
            pruefeNah(ab[size_t(k)], a[size_t(k)] + 3.0 * b[size_t(k)],
                      "F(a + 3b) = F(a) + 3F(b)", 1e-8);
        }
    }

    // ── Das Plan-Gedaechtnis ───────────────────────────────────────

    /// Zweimal dieselbe Laenge und Richtung heisst EIN Plan. Faellt
    /// das weg, baut der Dekoder je Fenster einen neuen Plan -- das
    /// ist nicht falsch, nur langsam, und zwar so langsam, dass es
    /// Fenster reisst.
    void derZweiteAufrufBautKeinenZweitenPlan()
    {
        Msk144Fft fft;
        std::vector<mshv_cdouble> x(128, mshv_cdouble(1.0, 0.0));

        QCOMPARE(fft.planCount(), 0);
        fft.four2a_c2c(x.data(), 128, -1, 1);
        QCOMPARE(fft.planCount(), 1);
        fft.four2a_c2c(x.data(), 128, -1, 1);
        QCOMPARE(fft.planCount(), 1);

        // Andere Richtung: eigener Plan.
        fft.four2a_c2c(x.data(), 128, +1, 1);
        QCOMPARE(fft.planCount(), 2);

        // Andere Laenge: eigener Plan.
        std::vector<mshv_cdouble> y(256, mshv_cdouble(1.0, 0.0));
        fft.four2a_c2c(y.data(), 256, -1, 1);
        QCOMPARE(fft.planCount(), 3);
    }

    /// Ein Plan, der schon im Gedaechtnis liegt, rechnet noch immer
    /// richtig -- der Puffer wird bei jedem Aufruf neu gefuellt, nicht
    /// nur beim ersten.
    void einGemerkterPlanRechnetBeimZweitenMalAuchRichtig()
    {
        Msk144Fft fft;
        const int n = 16;

        std::vector<mshv_cdouble> eins(n, mshv_cdouble(1.0, 0.0));
        fft.four2a_c2c(eins.data(), n, -1, 1);
        pruefeNah(eins[0], mshv_cdouble(double(n), 0.0), "erster Lauf");

        std::vector<mshv_cdouble> impuls(n, mshv_cdouble(0.0, 0.0));
        impuls[0] = mshv_cdouble(1.0, 0.0);
        fft.four2a_c2c(impuls.data(), n, -1, 1);
        QCOMPARE(fft.planCount(), 1);
        for (int k = 0; k < n; ++k) {
            pruefeNah(impuls[size_t(k)], mshv_cdouble(1.0, 0.0),
                      "zweiter Lauf auf demselben Plan");
        }
    }

    // ── Was NICHT gerechnet wird ───────────────────────────────────

    /// `iform != 1` ist bei MSK144 nie gerufen. Es darf nichts
    /// aendern -- und vor allem nicht mit einem ungebauten Plan
    /// rechnen, wie MSHVs `setup_c2c_d2c_()` es taete.
    void einUnbekanntesIformLaesstDasFeldInRuhe()
    {
        Msk144Fft fft;
        const int n = 16;
        std::vector<mshv_cdouble> x(n, mshv_cdouble(2.0, -3.0));
        const std::vector<mshv_cdouble> vorher = x;

        fft.four2a_c2c(x.data(), n, -1, 0);
        fft.four2a_c2c(x.data(), n, +1, -1);

        QCOMPARE(fft.planCount(), 0);
        for (int i = 0; i < n; ++i) {
            pruefeNah(x[size_t(i)], vorher[size_t(i)], "unberuehrt");
        }
    }

    void einUnbekanntesIsignLaesstDasFeldInRuhe()
    {
        Msk144Fft fft;
        const int n = 16;
        std::vector<mshv_cdouble> x(n, mshv_cdouble(2.0, -3.0));
        const std::vector<mshv_cdouble> vorher = x;

        fft.four2a_c2c(x.data(), n, 0, 1);
        fft.four2a_c2c(x.data(), n, 7, 1);

        QCOMPARE(fft.planCount(), 0);
        for (int i = 0; i < n; ++i) {
            pruefeNah(x[size_t(i)], vorher[size_t(i)], "unberuehrt");
        }
    }

    void nullzeigerUndNulllaengeStuerzenNicht()
    {
        Msk144Fft fft;
        fft.four2a_c2c(nullptr, 64, -1, 1);
        std::vector<mshv_cdouble> x(4, mshv_cdouble(1.0, 0.0));
        fft.four2a_c2c(x.data(), 0, -1, 1);
        fft.four2a_c2c(x.data(), -8, -1, 1);
        QCOMPARE(fft.planCount(), 0);
    }

    // ── Die Laengen, die der Dekoder wirklich ruft ─────────────────

    /// `analytic_msk144_2` arbeitet mit nfft als Zweierpotenz bis
    /// 2^20, `detectmsk144`/`msk144spd` mit NFFT. Ein Rundlauf ueber
    /// die Groessenordnung, die im Betrieb vorkommt, belegt, dass der
    /// Plan-Cache auch bei grossen Laengen traegt.
    void dieGrossenLaengenLaufenAuchRund()
    {
        Msk144Fft fft;
        for (int n : {512, 1024, 4096, 32768}) {
            std::vector<mshv_cdouble> x(static_cast<size_t>(n));
            for (int i = 0; i < n; ++i) {
                x[size_t(i)] = mshv_cdouble(std::sin(0.01 * i), 0.0);
            }
            const std::vector<mshv_cdouble> original = x;

            fft.four2a_c2c(x.data(), n, -1, 1);
            fft.four2a_c2c(x.data(), n, +1, 1);

            for (int i = 0; i < n; ++i) {
                const mshv_cdouble soll = double(n) * original[size_t(i)];
                const double d = std::abs(x[size_t(i)] - soll);
                QVERIFY2(d <= 1e-7 * double(n),
                         qPrintable(QStringLiteral("Rundlauf bei n=%1, i=%2, Abstand %3")
                                        .arg(n).arg(i).arg(d)));
            }
        }
    }
};

QTEST_MAIN(TstMsk144Fft)
#include "tst_msk144_fft.moc"
