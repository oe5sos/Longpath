// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - PskDecoder. Siehe PskDecoder.h.

#include "core/PskDecoder.h"

#include "core/PskVaricode.h"

#include <algorithm>
#include <cmath>

namespace Longpath {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr int kTaps = 257;
constexpr double kZwischenRate = 4000.0;     // nach der Summe ueber drei Proben
constexpr int kMaxCode = 1 << 12;            // laengster Code hat 10 Bit
} // namespace

PskDecoder::PskDecoder(QObject* parent)
    : QObject(parent)
{
    baueFilter();
    reset();
}

void PskDecoder::setMode(Mode m)
{
    if (m == m_mode) { return; }
    m_mode = m;
    baueFilter();
    reset();
}

void PskDecoder::setCenterHz(double hz)
{
    m_mitteHz = std::clamp(hz, 100.0, 3500.0);
    m_nachfuehrungHz = m_mitteHz;
}

void PskDecoder::setSquelch(int stufe)
{
    m_sperre = std::clamp(stufe, 0, 100);
}

// Stufe 0 = aus; 100 verlangt ein deutliches Signal. Im reinen Rauschen
// liegt die Guete bei etwa 1, bei einem sauberen Signal weit darueber.
double PskDecoder::schwelle() const
{
    if (m_sperre <= 0) { return 0.0; }
    return 1.2 + 4.0 * (m_sperre / 100.0);
}

void PskDecoder::baueFilter()
{
    // Tiefpass, Grenze = Schrittrate, Hann-Fenster; Abtastung auf 16
    // Proben je Symbol.
    const double fc = baud();
    m_taps.resize(kTaps);
    const int mitte = kTaps / 2;
    double summe = 0.0;
    for (int n = 0; n < kTaps; ++n) {
        const double x = n - mitte;
        const double a = 2.0 * fc / kZwischenRate;
        const double sinc = (x == 0.0) ? a : std::sin(kPi * a * x) / (kPi * x);
        const double fenster = 0.5 - 0.5 * std::cos(2.0 * kPi * n / (kTaps - 1));
        m_taps[n] = sinc * fenster;
        summe += m_taps[n];
    }
    for (double& t : m_taps) { t /= summe; }
    m_abtastTeiler = int(std::lround(kZwischenRate / (kBins * baud())));
    m_verlauf.assign(kTaps, std::complex<double>(0.0, 0.0));
}

void PskDecoder::reset()
{
    m_phase = 0.0;
    m_summe = {0.0, 0.0};
    m_summeZahl = 0;
    std::fill(m_verlauf.begin(), m_verlauf.end(), std::complex<double>(0.0, 0.0));
    m_verlaufPos = 0;
    m_abtastZaehler = 0;
    for (double& h : m_huelle) { h = 0.0; }
    m_bin = 0;
    m_mittePhase = kBins / 2;
    for (auto& b : m_letzteBins) { b = {0.0, 0.0}; }
    m_vorher = {0.0, 0.0};
    m_hatVorher = false;
    m_nutz = 0.0;
    m_quer = 1e-12;
    m_magMittel = 0.0;
    m_guete = 0.0;
    m_verriegelt = false;
    m_code = 0;
    m_symbole = 0;
    m_nachfuehrungHz = m_mitteHz;
}

void PskDecoder::feed(const float* proben, int n)
{
    if (!proben) { return; }
    for (int i = 0; i < n; ++i) {
        const double s = proben[i];
        const double w = 2.0 * kPi * m_nachfuehrungHz / kSampleRate;
        m_phase += w;
        if (m_phase > 2.0 * kPi) { m_phase -= 2.0 * kPi; }
        // Mischen nach unten.
        m_summe += std::complex<double>(s * std::cos(m_phase), -s * std::sin(m_phase));
        if (++m_summeZahl < 3) { continue; }
        const std::complex<double> z = m_summe;
        m_summe = {0.0, 0.0};
        m_summeZahl = 0;

        // In den Ring; nur jede m_abtastTeiler-te Probe wird gefiltert.
        m_verlauf[m_verlaufPos] = z;
        m_verlaufPos = (m_verlaufPos + 1) % kTaps;
        if (++m_abtastZaehler < m_abtastTeiler) { continue; }
        m_abtastZaehler = 0;

        std::complex<double> aus{0.0, 0.0};
        int idx = m_verlaufPos;                 // aeltester Eintrag
        for (int k = 0; k < kTaps; ++k) {
            aus += m_verlauf[idx] * m_taps[k];
            if (++idx == kTaps) { idx = 0; }
        }
        verarbeiteBin(aus);
    }
}

void PskDecoder::verarbeiteBin(std::complex<double> b)
{
    // Die Huellkurve je Bin: an der Symbolgrenze das Minimum.
    const double betrag = std::abs(b);
    m_huelle[m_bin] = 0.98 * m_huelle[m_bin] + 0.02 * betrag;

    m_letzteBins[0] = m_letzteBins[1];
    m_letzteBins[1] = m_letzteBins[2];
    m_letzteBins[2] = b;

    // Die Grenze neu bestimmen, wenn die Kurve genug Tiefe hat.
    double lo = m_huelle[0], hi = m_huelle[0], mittel = 0.0;
    int loIdx = 0;
    for (int k = 0; k < kBins; ++k) {
        mittel += m_huelle[k];
        if (m_huelle[k] < lo) { lo = m_huelle[k]; loIdx = k; }
        if (m_huelle[k] > hi) { hi = m_huelle[k]; }
    }
    mittel /= kBins;
    if (mittel > 0.0 && (hi - lo) / mittel > 0.25) {
        m_mittePhase = (loIdx + kBins / 2) % kBins;
    }

    // Die Mitte des Symbols: Mittelwert dreier Bins, die Mitte liegt in der Mitte.
    if (m_bin == (m_mittePhase + 1) % kBins) {
        verarbeiteSymbol(0.25 * m_letzteBins[0] + 0.5 * m_letzteBins[1]
                         + 0.25 * m_letzteBins[2]);
    }
    m_bin = (m_bin + 1) % kBins;
}

void PskDecoder::verarbeiteSymbol(std::complex<double> z)
{
    ++m_symbole;
    if (!m_hatVorher) {
        m_vorher = z;
        m_hatVorher = true;
        return;
    }
    const std::complex<double> d = z * std::conj(m_vorher);
    m_vorher = z;
    const bool bit = d.real() > 0.0;
    // Die Datenumkehr herausrechnen: danach liegt ein Signal auf der
    // reellen Achse, Rauschen verteilt sich auf beide.
    const std::complex<double> dd = bit ? d : -d;

    const double a = std::abs(dd);
    if (a > 0.0) {
        const double rel = dd.real() / a;      // cos der Restphase
        m_nutz = 0.97 * m_nutz + 0.03 * std::abs(dd.real());
        m_quer = 0.97 * m_quer + 0.03 * std::abs(dd.imag()) + 1e-18;
        m_guete = m_nutz / m_quer;
        (void)rel;
    }
    // Nachfuehrung: schon VOR dem Verriegeln, sonst kommt eine Ablage
    // von mehr als ein paar Hz nie zur Ruhe. Quadrieren nimmt die
    // Daten (0/180 Grad) heraus; der halbe Winkel ist die Phasen-
    // drehung je Symbol, eindeutig bis +-baud/2.
    m_magMittel = 0.98 * m_magMittel + 0.02 * std::abs(d);
    if (m_afc && std::abs(d) > 0.5 * m_magMittel) {
        const std::complex<double> q = (d / std::abs(d)) * (d / std::abs(d));
        const double dphi = 0.5 * std::atan2(q.imag(), q.real());
        const double df = dphi * baud() / (2.0 * kPi);
        m_nachfuehrungHz += 0.06 * df;
        m_nachfuehrungHz = std::clamp(m_nachfuehrungHz,
                                      m_mitteHz - kAfcBereichHz,
                                      m_mitteHz + kAfcBereichHz);
    }
    const bool vorher = m_verriegelt;
    m_verriegelt = m_symbole > 24 && m_guete >= std::max(schwelle(), 1.2);
    if (!m_verriegelt) {
        if (vorher) { m_code = 0; }
        return;
    }

    // Varicode: zwei Nullen beenden ein Zeichen.
    m_code = (m_code << 1) | (bit ? 1u : 0u);
    if (m_code >= quint32(kMaxCode)) { m_code = 0; return; }
    if ((m_code & 3u) == 0u) {
        const quint32 zeichenCode = m_code >> 2;
        m_code = 0;
        if (zeichenCode != 0) {
            const int c = PskVaricode::zeichen(zeichenCode);
            if (c >= 0) {
                QString t;
                if (c == 13 || c == 10) { t = QStringLiteral("\n"); }
                else if (c >= 32 && c < 127) { t = QString(QChar(c)); }
                if (!t.isEmpty()) { emit textDecoded(t); }
            }
        }
    }
}

} // namespace Longpath
