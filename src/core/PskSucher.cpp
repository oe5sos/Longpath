// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - PskSucher. Siehe PskSucher.h.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#include "PskSucher.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace Longpath {
namespace {

constexpr double kPi = 3.14159265358979323846;

// Iterative Radix-2-FFT an Ort und Stelle.
void fft(std::vector<std::complex<double>>& a)
{
    const int n = int(a.size());
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) { j ^= bit; }
        j ^= bit;
        if (i < j) { std::swap(a[i], a[j]); }
    }
    for (int len = 2; len <= n; len <<= 1) {
        const double w = -2.0 * kPi / len;
        const std::complex<double> wl(std::cos(w), std::sin(w));
        for (int i = 0; i < n; i += len) {
            std::complex<double> v(1.0, 0.0);
            for (int k = 0; k < len / 2; ++k) {
                const std::complex<double> x = a[i + k];
                const std::complex<double> y = a[i + k + len / 2] * v;
                a[i + k] = x + y;
                a[i + k + len / 2] = x - y;
                v *= wl;
            }
        }
    }
}

} // namespace

PskSucher::PskSucher()
    : m_puffer(kPunkte, 0.0f)
    , m_fenster(kPunkte)
    , m_leistung(kPunkte / 2, 0.0)
{
    for (int i = 0; i < kPunkte; ++i) {
        m_fenster[i] = 0.5 - 0.5 * std::cos(2.0 * kPi * i / (kPunkte - 1));
    }
}

void PskSucher::reset()
{
    std::fill(m_puffer.begin(), m_puffer.end(), 0.0f);
    std::fill(m_leistung.begin(), m_leistung.end(), 0.0);
    m_pos = 0;
    m_spektren = 0;
}

void PskSucher::feed(const float* proben, int n)
{
    if (!proben) { return; }
    for (int i = 0; i < n; ++i) {
        m_puffer[m_pos++] = proben[i];
        if (m_pos == kPunkte) {
            rechne();
            m_pos = 0;
        }
    }
}

void PskSucher::rechne()
{
    std::vector<std::complex<double>> a(kPunkte);
    for (int i = 0; i < kPunkte; ++i) { a[i] = m_puffer[i] * m_fenster[i]; }
    fft(a);
    // Gleitend mitteln (etwa drei Spektren = 1 s): eine Spur mit Pausen
    // im Text bleibt sichtbar, ein kurzer Knack nicht.
    const double neu = m_spektren == 0 ? 1.0 : 0.3;
    for (int k = 0; k < kPunkte / 2; ++k) {
        m_leistung[k] = (1.0 - neu) * m_leistung[k] + neu * std::norm(a[k]);
    }
    ++m_spektren;
}

QVector<double> PskSucher::kandidaten(double breiteHz, int hoechstens) const
{
    QVector<double> aus;
    if (m_spektren < 2) { return aus; }
    const double hzJeBin = double(kRate) / kPunkte;
    const int von = int(kVonHz / hzJeBin);
    const int bis = std::min(int(kBisHz / hzJeBin), kPunkte / 2 - 1);
    const int halb = std::max(1, int(std::lround(breiteHz / hzJeBin)));
    if (bis - von < 8 * halb) { return aus; }

    // Ueber die Breite einer Spur geglaettet.
    std::vector<double> g(kPunkte / 2, 0.0);
    for (int k = von; k <= bis; ++k) {
        double s = 0.0;
        for (int j = -halb; j <= halb; ++j) {
            const int m = k + j;
            if (m >= 0 && m < kPunkte / 2) { s += m_leistung[m]; }
        }
        g[k] = s;
    }
    std::vector<double> band(g.begin() + von, g.begin() + bis + 1);
    std::nth_element(band.begin(), band.begin() + band.size() / 2, band.end());
    const double boden = band[band.size() / 2];
    if (boden <= 0.0) { return aus; }

    struct Spur { double hz; double staerke; };
    std::vector<Spur> spuren;
    const int nachbar = 2 * halb;        // Abstand zweier Spuren
    const int rand = 4 * halb;           // dort muss es abgefallen sein
    for (int k = von + nachbar; k <= bis - nachbar; ++k) {
        const double v = g[k];
        if (v < 4.0 * boden) { continue; }            // 6 dB ueber dem Median
        bool hoechster = true;
        for (int j = -nachbar; j <= nachbar && hoechster; ++j) {
            if (j != 0 && g[k + j] > v) { hoechster = false; }
            if (j > 0 && g[k + j] == v) { hoechster = false; }
        }
        if (!hoechster) { continue; }
        // Schmal: links und rechts ausserhalb der Spur deutlich weniger.
        const int l = std::max(von, k - rand), r = std::min(bis, k + rand);
        if (g[l] > 0.5 * v || g[r] > 0.5 * v) { continue; }
        // Ein einzelner Traeger (Stoerer, Pfeifstelle) steckt fast ganz in
        // drei Bins; PSK31 verteilt sich ueber die Spur (im Leerlauf zwei
        // Linien bei +-15,6 Hz, die Mitte ist dann sogar leer).
        double spitzeWo = 0.0;
        for (int j = -halb; j <= halb; ++j) { spitzeWo = std::max(spitzeWo, m_leistung[k + j]); }
        int nahe = 0;
        for (int j = -halb; j <= halb; ++j) {
            if (m_leistung[k + j] >= 0.25 * spitzeWo) { ++nahe; }
        }
        if (nahe <= 3) { continue; }
        // Schwerpunkt fuer die genaue Mitte.
        double summe = 0.0, gewicht = 0.0;
        for (int j = -halb; j <= halb; ++j) {
            const double p = m_leistung[k + j];
            summe += p * (k + j);
            gewicht += p;
        }
        const double bin = gewicht > 0.0 ? summe / gewicht : k;
        spuren.push_back({bin * hzJeBin, v / boden});
    }
    std::sort(spuren.begin(), spuren.end(),
              [](const Spur& a, const Spur& b) { return a.staerke > b.staerke; });
    for (const Spur& s : spuren) {
        if (aus.size() >= hoechstens) { break; }
        aus.append(s.hz);
    }
    return aus;
}

} // namespace Longpath
