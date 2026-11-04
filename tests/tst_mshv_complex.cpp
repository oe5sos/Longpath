// no-port-check: Longpath-eigener Pruefstand.
// =================================================================
// tests/tst_mshv_complex.cpp  (Longpath)
// =================================================================
//
// Rechnet die Uebersetzungsschicht fuer MSHVs Komplexe WIRKLICH wie
// das Original?
//
// ── Worum es geht ───────────────────────────────────────────────────
//
// MSHVs MSK144-Dekoder rechnet mit C99-Komplexen (`_Complex`).
// `third_party/mshv_msk144/mshv_complex.h` bildet das auf
// `std::complex<double>` ab, damit der Dekoder auch mit MSVC
// uebersetzt — und, wie sich zeigte, ueberhaupt mit Clang in C++:
//
//     clang++ -std=c++20: error: use of undeclared identifier 'I'
//     clang++ -std=c++20: error: use of undeclared identifier '_Complex_I'
//
// In C++ zieht `<complex.h>` die C++-Bibliothek, und die imaginaere
// Einheit der C-Welt gibt es dort nicht. MSHVs Weg
// (`#define complex _Complex`) scheitert also nicht erst bei MSVC,
// sondern schon hier.
//
// ── Warum dieser Lauf ───────────────────────────────────────────────
//
// Eine Schicht, die „ungefaehr dasselbe" rechnet, ist in einem
// DSP-Dekoder wertlos: ein vertauschtes Vorzeichen im Imaginaerteil
// ergibt immer noch Zahlen, nur falsche. Die Erwartungswerte hier
// sind **gemessen**, nicht gerechnet — aus einem C99-Programm mit
// denselben Ausdruecken, uebersetzt mit `clang -std=c99`:
//
//     cb=1.0+3.0i c=0.0+0.0i s=1.755+0.959i p=5.0+5.0i
//     cabs=2.2361 creal=1.0 cimag=2.0 sum=9.0+6.0i conj=1.0
//
// Geprueft werden genau die Ausdrucksformen, die im Dekoder
// vorkommen -- mit der Zeilennummer, an der sie dort stehen.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest/QtTest>

#include "mshv_complex.h"

#include <cmath>

class TstMshvComplex : public QObject
{
    Q_OBJECT

private slots:

    // `cb_msk144[i] = cbi[i] + cbq[i]*I;`  (msk144_decode.cpp:85)
    void einComplexAusRealUndImaginaerteil()
    {
        const double cbi = 1.0, cbq = 3.0;
        const mshv_cdouble cb = cbi + cbq * mshv_I;
        QCOMPARE(mshv_creal(cb), 1.0);
        QCOMPARE(mshv_cimag(cb), 3.0);
    }

    // `c[j] = 0.0+0.0*I;`  (msk144_decode.cpp:156, :168, :271)
    void dieNullIstEineNull()
    {
        const mshv_cdouble c = 0.0 + 0.0 * mshv_I;
        QCOMPARE(mshv_creal(c), 0.0);
        QCOMPARE(mshv_cimag(c), 0.0);
    }

    // `s_corrs[i] = amp*(cos(ps)+sin(ps)*I);`  (msk144_decode.cpp:193)
    //
    // Der Zeiger auf dem Einheitskreis, mit Betrag multipliziert --
    // die Form, in der der Dekoder seine Korrelationskerne baut.
    void einZeigerMitBetragUndWinkel()
    {
        const double amp = 2.0, ps = 0.5;
        const mshv_cdouble s = amp * (std::cos(ps) + std::sin(ps) * mshv_I);
        // Gemessen aus C99, auf drei Stellen.
        QVERIFY2(std::abs(mshv_creal(s) - 1.755) < 0.0005,
                 qPrintable(QString::number(mshv_creal(s), 'f', 6)));
        QVERIFY2(std::abs(mshv_cimag(s) - 0.959) < 0.0005,
                 qPrintable(QString::number(mshv_cimag(s), 'f', 6)));
        // Und der Betrag ist genau der, der hineinging.
        QVERIFY(std::abs(mshv_cabs(s) - amp) < 1e-12);
    }

    // `mp[i] = a[i]*b[i];`  (mplay_dca_dca_dca, :432)
    void dieMultiplikationZweierComplex()
    {
        const mshv_cdouble a(1.0, 2.0), b(3.0, -1.0);
        const mshv_cdouble p = a * b;
        // (1+2i)(3-i) = 3 - i + 6i - 2i² = 3 + 5i + 2 = 5 + 5i
        QCOMPARE(mshv_creal(p), 5.0);
        QCOMPARE(mshv_cimag(p), 5.0);
    }

    // `cabs`, `creal`, `cimag` -- zusammen 35 Aufrufe im Dekoder.
    void betragUndTeile()
    {
        const mshv_cdouble a(1.0, 2.0);
        QVERIFY(std::abs(mshv_cabs(a) - 2.2360679774997896) < 1e-15);
        QCOMPARE(mshv_creal(a), 1.0);
        QCOMPARE(mshv_cimag(a), 2.0);
    }

    // `sum_dca_mplay_conj_dca`: Summe von a*conj(b) -- der Kern jeder
    // Korrelation im Dekoder.
    void summeMitKonjugiertem()
    {
        const mshv_cdouble a(1.0, 2.0), b(3.0, -1.0);
        // (1+2i)·conj(3-i) = (1+2i)(3+i) = 3 + i + 6i - 2 = 1 + 7i
        const mshv_cdouble q = a * mshv_conj(b);
        QCOMPARE(mshv_creal(q), 1.0);
        QCOMPARE(mshv_cimag(q), 7.0);
    }

    void summeUndZuweisung()
    {
        mshv_cdouble a(1.0, 2.0);
        const mshv_cdouble b(3.0, -1.0);
        mshv_cdouble sum = a + b;
        sum += a * b;
        QCOMPARE(mshv_creal(sum), 9.0);
        QCOMPARE(mshv_cimag(sum), 6.0);
    }

    // ── Die Voraussetzung, nicht nur das Ergebnis ──────────────────
    //
    // `std::complex<double>` MUSS dasselbe Speicherbild haben wie
    // zwei aufeinanderfolgende `double` -- der Dekoder reicht Felder
    // davon an Rechenschleifen weiter und indiziert hinein. C++11
    // §26.4/4 garantiert es; hier steht es als Lauf, damit eine
    // Werkzeugkette, die sich nicht daran haelt, auffaellt.
    void dasSpeicherbildStimmt()
    {
        QCOMPARE(sizeof(mshv_cdouble), 2 * sizeof(double));
        mshv_cdouble feld[3] = {{1, 2}, {3, 4}, {5, 6}};
        const double* roh = reinterpret_cast<const double*>(feld);
        QCOMPARE(roh[0], 1.0);
        QCOMPARE(roh[1], 2.0);
        QCOMPARE(roh[4], 5.0);
        QCOMPARE(roh[5], 6.0);
    }
};

QTEST_APPLESS_MAIN(TstMshvComplex)
#include "tst_mshv_complex.moc"
