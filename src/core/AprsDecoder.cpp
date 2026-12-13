// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - AprsDecoder. Siehe AprsDecoder.h.

#include "core/AprsDecoder.h"

#include <cmath>

namespace Longpath {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kMarkHz  = 1200.0;
constexpr double kSpaceHz = 2200.0;
constexpr double kBaud    = 1200.0;
constexpr int kMaxBytes   = 400;                 // laenger ist kein APRS-Rahmen
} // namespace

AprsDecoder::AprsDecoder(QObject* parent)
    : QObject(parent)
{
    reset();
}

void AprsDecoder::reset()
{
    m_phaseM = m_phaseS = 0.0;
    for (int i = 0; i < kBitLen; ++i) { m_ringM[i] = m_ringS[i] = {0.0, 0.0}; }
    m_sumM = m_sumS = {0.0, 0.0};
    m_ringPos = 0;
    m_takt = 0.0;
    m_letzteEntscheidung = 0;
    m_vorigerPegel = 0;
    m_schieber = 0;
    m_einsen = 0;
    m_imRahmen = false;
    m_puffer.clear();
    m_bitAkku = 0;
    m_bitZahl = 0;
}

void AprsDecoder::feed(const float* proben, int n)
{
    if (!proben) { return; }
    const double wM = 2.0 * kPi * kMarkHz / kSampleRate;
    const double wS = 2.0 * kPi * kSpaceHz / kSampleRate;
    for (int k = 0; k < n; ++k) {
        const double x = proben[k];
        m_phaseM += wM; if (m_phaseM > 2.0 * kPi) { m_phaseM -= 2.0 * kPi; }
        m_phaseS += wS; if (m_phaseS > 2.0 * kPi) { m_phaseS -= 2.0 * kPi; }
        const std::complex<double> zm(x * std::cos(m_phaseM), -x * std::sin(m_phaseM));
        const std::complex<double> zs(x * std::cos(m_phaseS), -x * std::sin(m_phaseS));

        // Gleitende Summe ueber eine Bitlaenge.
        m_sumM += zm - m_ringM[m_ringPos];
        m_sumS += zs - m_ringS[m_ringPos];
        m_ringM[m_ringPos] = zm;
        m_ringS[m_ringPos] = zs;
        m_ringPos = (m_ringPos + 1) % kBitLen;

        const int entscheid = std::norm(m_sumM) > std::norm(m_sumS) ? 1 : 0;

        // Bittakt: die Bitlaengen-Summe haengt eine halbe Bitlaenge
        // hinterher, ein Wechsel der Entscheidung faellt also auf die
        // Bitgrenze + 0,5. Der Zaehler wird so nachgezogen, dass er dort
        // auf 0,5 steht; er laeuft dann bei 1,0 uebers Bit-Ende.
        if (entscheid != m_letzteEntscheidung) {
            m_takt += (0.5 - m_takt) * 0.25;
        }
        m_letzteEntscheidung = entscheid;
        m_takt += kBaud / kSampleRate;
        if (m_takt >= 1.0) {
            m_takt -= 1.0;
            bit(entscheid);
        }
    }
}

// NRZI: kein Wechsel = 1, Wechsel = 0.
void AprsDecoder::bit(int pegel)
{
    const int b = (pegel == m_vorigerPegel) ? 1 : 0;
    m_vorigerPegel = pegel;
    hdlcBit(b);
}

void AprsDecoder::hdlcBit(int b)
{
    // Flaggenerkennung auf dem Rohbitstrom.
    m_schieber = quint8((m_schieber >> 1) | (b ? 0x80 : 0));
    if (m_schieber == 0x7E) {
        // Die sieben Bits der Flagge sind schon im Byteleser; ein ganzer
        // Rahmen hat darum genau sieben uebrig.
        if (m_imRahmen && m_puffer.size() >= 17 && m_bitZahl == 7) {
            rahmenFertig();
        }
        m_imRahmen = true;
        m_puffer.clear();
        m_bitAkku = 0;
        m_bitZahl = 0;
        m_einsen = 0;
        return;
    }
    if (!m_imRahmen) { return; }

    if (b) {
        ++m_einsen;
        if (m_einsen >= 7) {            // Abbruch (sieben Einsen)
            m_imRahmen = false;
            m_puffer.clear();
            return;
        }
    } else {
        const bool gestopft = (m_einsen == 5);
        m_einsen = 0;
        if (gestopft) { return; }       // die Null nach fuenf Einsen faellt weg
    }

    // Bit (LSB zuerst) in Bytes sammeln.
    m_bitAkku |= quint32(b) << m_bitZahl;
    if (++m_bitZahl == 8) {
        m_puffer.append(char(m_bitAkku & 0xFF));
        m_bitAkku = 0;
        m_bitZahl = 0;
        if (m_puffer.size() > kMaxBytes) { m_imRahmen = false; m_puffer.clear(); }
    }
}

void AprsDecoder::rahmenFertig()
{
    const QByteArray ohne = m_puffer.left(m_puffer.size() - 2);
    const quint16 soll = quint16(quint8(m_puffer[m_puffer.size() - 2])
                                 | (quint8(m_puffer[m_puffer.size() - 1]) << 8));
    if (Ax25Aprs::crc16(ohne) != soll) { ++m_schlecht; return; }
    const Ax25Frame f = Ax25Aprs::parseFrame(ohne);
    if (!f.valid) { ++m_schlecht; return; }
    ++m_gut;
    emit frameDecoded(f, ohne);
}

} // namespace Longpath
