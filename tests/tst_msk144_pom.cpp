// no-port-check: Longpath-eigener Pruefstand.
// =================================================================
// tests/tst_msk144_pom.cpp  (Longpath)
// =================================================================
//
// Die acht Fortran-Idiome, die MSHVs MSK144-Dekoder braucht.
//
// ── Warum sie einen eigenen Lauf bekommen ───────────────────────────
//
// Sie sehen harmlos aus — ein Feld drehen, das Groesste finden, eine
// Summe bilden. Genau darum sind sie gefaehrlich: wer sie beim
// Herausloesen aus MSHVs Sammelklasse falsch abschreibt, bekommt
// trotzdem Zahlen, und der Dekoder darueber findet dann eben nichts.
// Ein stiller Fehler in einer Hilfsfunktion ist von „kein Signal da"
// nicht zu unterscheiden.
//
// Die Erwartungswerte sind von Hand gerechnet, nicht aus dem Code
// abgelesen.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest/QtTest>

#include "msk144_pom.h"

class TstMsk144Pom : public QObject
{
    Q_OBJECT

private slots:

    // ── cshift: Fortrans zyklisches Verschieben ─────────────────────
    //
    // Positives `ish` schiebt nach LINKS: was vorne herausfaellt,
    // kommt hinten wieder herein. Wer die Richtung verwechselt,
    // verschiebt den Korrelationskern des Dekoders um die halbe
    // Rahmenlaenge — und findet nie wieder etwas.
    void cshiftDrehtNachLinks()
    {
        mshv_cdouble a[4] = {{1,0},{2,0},{3,0},{4,0}};
        cshift1(a, 4, 1);
        QCOMPARE(mshv_creal(a[0]), 2.0);
        QCOMPARE(mshv_creal(a[1]), 3.0);
        QCOMPARE(mshv_creal(a[2]), 4.0);
        QCOMPARE(mshv_creal(a[3]), 1.0);   // zyklisch: die 1 kommt hinten
    }

    void cshiftDrehtAuchNachRechts()
    {
        mshv_cdouble a[4] = {{1,0},{2,0},{3,0},{4,0}};
        cshift1(a, 4, -1);
        QCOMPARE(mshv_creal(a[0]), 4.0);   // die 4 kommt vorne
        QCOMPARE(mshv_creal(a[1]), 1.0);
        QCOMPARE(mshv_creal(a[2]), 2.0);
        QCOMPARE(mshv_creal(a[3]), 3.0);
    }

    void cshiftUmNullLaesstAllesStehen()
    {
        mshv_cdouble a[3] = {{7,1},{8,2},{9,3}};
        cshift1(a, 3, 0);
        QCOMPARE(mshv_creal(a[0]), 7.0);
        QCOMPARE(mshv_cimag(a[2]), 3.0);
    }

    // Und der Imaginaerteil fährt mit — ein `cshift`, der nur den
    // Realteil dreht, wäre im Dekoder sofort tödlich.
    void cshiftNimmtDenImaginaerteilMit()
    {
        mshv_cdouble a[3] = {{1,10},{2,20},{3,30}};
        cshift1(a, 3, 1);
        QCOMPARE(mshv_creal(a[0]), 2.0);
        QCOMPARE(mshv_cimag(a[0]), 20.0);
        QCOMPARE(mshv_creal(a[2]), 1.0);
        QCOMPARE(mshv_cimag(a[2]), 10.0);
    }

    // ── maxloc gibt den INDEX, nicht den Wert ───────────────────────
    //
    // Fortrans `maxloc` zaehlt ab 1, MSHVs Nachbau ab 0. Wer hier
    // einen Offset einbaut oder weglaesst, verschiebt jeden Fund um
    // ein Abtastintervall.
    void maxlocGibtDenIndexNullbasiert()
    {
        double a[5] = {1.0, 7.0, 3.0, 2.0, 5.0};
        QCOMPARE(maxloc_da_beg_to_end(a, 0, 5), 1);
        QCOMPARE(maxval_da_beg_to_end(a, 0, 5), 7.0);
    }

    // Der Bereich ist halboffen: `a_end` gehoert NICHT dazu.
    void derBereichIstHalboffen()
    {
        double a[5] = {1.0, 2.0, 3.0, 99.0, 5.0};
        // Bis 3 heisst: Index 0,1,2 -- die 99 auf Index 3 zaehlt nicht.
        QCOMPARE(maxloc_da_beg_to_end(a, 0, 3), 2);
        QCOMPARE(maxval_da_beg_to_end(a, 0, 3), 3.0);
    }

    // ── Der Unterschied, der die zwei Fassungen rechtfertigt ────────
    //
    // Bei GLEICHSTAND nimmt die Vorwaertssuche den ersten, die
    // Rueckwaertssuche den letzten — beide vergleichen mit `>`, nicht
    // `>=`. Das ist der einzige Unterschied zwischen ihnen, und er
    // ist der Grund, dass es beide gibt. Wer sie zusammenlegt, aendert
    // das Verhalten des Dekoders an genau den Stellen, an denen zwei
    // Spitzen gleich hoch sind.
    void beiGleichstandEntscheidetDieRichtung()
    {
        double a[5] = {1.0, 9.0, 3.0, 9.0, 2.0};
        QCOMPARE(maxloc_da_beg_to_end(a, 0, 5), 1);   // der erste
        QCOMPARE(maxloc_da_end_to_beg(a, 0, 5), 3);   // der letzte
    }

    // ── indexx: indirekt sortieren ──────────────────────────────────
    //
    // `arr` bleibt unberuehrt, `indx` kommt so heraus, dass
    // `arr[indx[0]] <= arr[indx[1]] <= …`. Wer hier `arr` selbst
    // sortiert, zerstoert dem Dekoder die Daten unter den Fuessen.
    void indexxSortiertIndirekt()
    {
        double arr[5]  = {5.0, 1.0, 4.0, 2.0, 3.0};
        double kopie[5] = {5.0, 1.0, 4.0, 2.0, 3.0};
        int indx[5] = {};
        indexx_msk(arr, 5, indx);

        // Aufsteigend ueber die Indizes gelesen.
        for (int i = 1; i < 5; ++i) {
            QVERIFY2(arr[indx[i-1]] <= arr[indx[i]],
                     qPrintable(QStringLiteral("Platz %1: %2 > %3")
                                    .arg(i).arg(arr[indx[i-1]])
                                    .arg(arr[indx[i]])));
        }
        // Und `arr` ist unveraendert.
        for (int i = 0; i < 5; ++i) { QCOMPARE(arr[i], kopie[i]); }
    }

    // ── Die Korrelationssumme ───────────────────────────────────────
    //
    // `sum(a[i] * conj(b[k]))`. Das `conj` ist der Punkt: ohne es
    // waere es keine Korrelation, sondern eine Faltung — und der
    // Dekoder faende die Synchronisierung nie.
    void dieSummeKonjugiertDenZweitenFaktor()
    {
        mshv_cdouble a[2] = {{1,2},{3,4}};
        mshv_cdouble b[2] = {{1,1},{1,-1}};
        // (1+2i)(1-i) = 1 - i + 2i + 2 = 3 + i
        // (3+4i)(1+i) = 3 + 3i + 4i - 4 = -1 + 7i
        // Summe = 2 + 8i
        const mshv_cdouble s = sum_dca_mplay_conj_dca(a, 0, 2, b);
        QCOMPARE(mshv_creal(s), 2.0);
        QCOMPARE(mshv_cimag(s), 8.0);
    }

    // Ohne `conj` käme etwas anderes heraus — der Fall hält fest,
    // WIE anders, damit eine Verwechslung auffällt.
    void ohneKonjugationWaereEsEtwasAnderes()
    {
        mshv_cdouble a[2] = {{1,2},{3,4}};
        mshv_cdouble b[2] = {{1,1},{1,-1}};
        mshv_cdouble ohne = a[0]*b[0] + a[1]*b[1];
        // (1+2i)(1+i) = -1 + 3i ; (3+4i)(1-i) = 7 + i ; Summe 6 + 4i
        QCOMPARE(mshv_creal(ohne), 6.0);
        QCOMPARE(mshv_cimag(ohne), 4.0);
        const mshv_cdouble mit = sum_dca_mplay_conj_dca(a, 0, 2, b);
        QVERIFY(mshv_creal(mit) != mshv_creal(ohne));
    }

    // ── Nullen ──────────────────────────────────────────────────────
    void nullenSetztNurDenBereich()
    {
        double d[5] = {1,2,3,4,5};
        zero_double_beg_end(d, 1, 4);
        QCOMPARE(d[0], 1.0);          // davor unberuehrt
        QCOMPARE(d[1], 0.0);
        QCOMPARE(d[3], 0.0);
        QCOMPARE(d[4], 5.0);          // dahinter unberuehrt (halboffen)
    }

    void nullenSetztAuchDenImaginaerteil()
    {
        mshv_cdouble c[3] = {{1,1},{2,2},{3,3}};
        zero_double_comp_beg_end(c, 0, 2);
        QCOMPARE(mshv_creal(c[0]), 0.0);
        QCOMPARE(mshv_cimag(c[0]), 0.0);
        QCOMPARE(mshv_cimag(c[1]), 0.0);
        QCOMPARE(mshv_cimag(c[2]), 3.0);   // halboffen
    }
};

QTEST_APPLESS_MAIN(TstMsk144Pom)
#include "tst_msk144_pom.moc"
