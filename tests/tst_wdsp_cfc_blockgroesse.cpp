// SPDX-License-Identifier: GPL-2.0-or-later
// tests/tst_wdsp_cfc_blockgroesse.cpp (Longpath)
//
// CFC (WDSP cfcomp.c) sammelt den Eingang in einem Ring und rechnet daraus
// ueberlappende Rahmen (2048 Werte, Vorschub 512). Bei einer Blockgroesse
// zwischen Vorschub und Rahmen -- "Buffer Size" 1024 im TX -- war der Ring
// um 512 Werte zu klein: neue Werte ueberschrieben ungelesene.
//
// Pruefmass: Die Rahmen liegen im Eingangsstrom an denselben Stellen, gleich
// in welchen Bloecken er ankommt. Der Ausgang muss darum bei jeder
// Blockgroesse derselbe sein, nur verschoben.
// no-port-check: Longpath-original.

#include <QtTest/QtTest>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

extern "C" {
struct _cfcomp;
typedef struct _cfcomp* CFCOMP;
CFCOMP create_cfcomp(int run, int position, int peq_run, int size, double* in,
                     double* out, int fsize, int ovrlp, int rate, int wintype,
                     int comp_method, int nfreqs, double precomp, double prepeq,
                     double* F, double* G, double* E, double mtau, double dtau);
void destroy_cfcomp(CFCOMP a);
void xcfcomp(CFCOMP a, int pos);
}

namespace {

// Geometrie wie in TXA.c.
constexpr int kFsize   = 2048;
constexpr int kOvrlp   = 4;
constexpr int kRate    = 96000;

constexpr int kSamples = 65536;   // durch jede Blockgroesse teilbar
constexpr int kRefSize = 256;     // kleiner als der Vorschub, nie betroffen
constexpr int kMaxLag  = 8192;
constexpr int kSettled = 16384;
constexpr int kCompare = kSamples - kSettled - kMaxLag;
constexpr double kSame = 1.0e-9;

std::vector<double> noise()
{
    std::mt19937 gen(4711);
    std::vector<double> v(kSamples);
    for (double& x : v) {
        x = (static_cast<double>(gen()) / static_cast<double>(gen.max()) - 0.5)
            * 0.01;
    }
    return v;
}

std::vector<double> throughCfc(const std::vector<double>& in, int bsize)
{
    double F[5] = {200.0, 1000.0, 2000.0, 3000.0, 4000.0};
    double G[5] = {};
    double E[5] = {};
    std::vector<double> buf(2 * bsize, 0.0);   // I/Q verschraenkt, in = out
    CFCOMP a = create_cfcomp(1, 0, 0, bsize, buf.data(), buf.data(), kFsize,
                             kOvrlp, kRate, 1, 0, 5, 0.0, 0.0, F, G, E,
                             0.25, 0.50);
    std::vector<double> out;
    out.reserve(in.size());
    for (size_t n = 0; n + bsize <= in.size(); n += bsize) {
        for (int i = 0; i < bsize; ++i) {
            buf[2 * i]     = in[n + i];
            buf[2 * i + 1] = 0.0;
        }
        xcfcomp(a, 0);
        for (int i = 0; i < bsize; ++i) {
            out.push_back(buf[2 * i]);
        }
    }
    destroy_cfcomp(a);
    return out;
}

// Groesster Abstand zwischen out[n] und ref[n - lag] im eingeschwungenen Teil.
double mismatch(const std::vector<double>& out, const std::vector<double>& ref,
                int lag, int count)
{
    double worst = 0.0;
    for (int n = kSettled; n < kSettled + count; ++n) {
        worst = std::max(worst, std::fabs(out[n] - ref[n - lag]));
    }
    return worst;
}

double rms(const std::vector<double>& v)
{
    double sum = 0.0;
    for (int n = kSettled; n < kSettled + kCompare; ++n) {
        sum += v[n] * v[n];
    }
    return std::sqrt(sum / kCompare);
}

} // namespace

class TstWdspCfcBlockgroesse : public QObject {
    Q_OBJECT

private slots:
    // Voraussetzung: ein stummer Ausgang waere bei jeder Blockgroesse gleich.
    void referenceCarriesSignal()
    {
        const std::vector<double> in = noise();
        const std::vector<double> ref = throughCfc(in, kRefSize);
        QCOMPARE(ref.size(), in.size());
        QVERIFY(rms(ref) > 0.5 * rms(in));
    }

    void sameOutputForEveryBlockSize_data()
    {
        QTest::addColumn<int>("bsize");
        for (int bsize : {64, 128, 512, 1024, 2048, 4096}) {
            QTest::addRow("%d", bsize) << bsize;
        }
    }

    void sameOutputForEveryBlockSize()
    {
        QFETCH(int, bsize);
        const std::vector<double> in = noise();
        const std::vector<double> ref = throughCfc(in, kRefSize);
        const std::vector<double> out = throughCfc(in, bsize);
        QCOMPARE(out.size(), ref.size());

        // Die Laufzeit haengt an der Blockgroesse: erst die Verschiebung
        // suchen, dann ueber die ganze Strecke vergleichen.
        bool found = false;
        for (int lag = -kMaxLag; lag <= kMaxLag && !found; ++lag) {
            found = mismatch(out, ref, lag, 128) < kSame
                    && mismatch(out, ref, lag, kCompare) < kSame;
        }
        QVERIFY2(found, "Ausgang ist bei keiner Verschiebung der Referenz gleich");
    }
};

QTEST_APPLESS_MAIN(TstWdspCfcBlockgroesse)
#include "tst_wdsp_cfc_blockgroesse.moc"
