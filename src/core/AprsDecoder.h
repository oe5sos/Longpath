// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - AprsDecoder: Packet-Radio / APRS empfangen (AFSK 1200 Bd,
// Bell 202, AX.25). Nur Dekodieren.
//
// Longpath-eigen. Der Weg: 12 kHz mono -> Mischer auf Mark (1200 Hz)
// und Space (2200 Hz), je ueber eine Bitlaenge gemittelt -> Entscheidung
// nach der groesseren Huellkurve -> Bittakt-Regelkreis (Nachziehen an den
// Tonwechseln) -> NRZI -> HDLC (Flag 0x7E, Bitstopfen, CRC-16/X.25) ->
// Ax25Aprs. Kein fremder Quelltext.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#pragma once

#include "core/Ax25Aprs.h"

#include <QObject>

#include <complex>

namespace Longpath {

class AprsDecoder : public QObject {
    Q_OBJECT
public:
    static constexpr int kSampleRate = 12000;

    explicit AprsDecoder(QObject* parent = nullptr);

    /// Eingang: 12 kHz, mono.
    void feed(const float* proben, int n);
    void reset();

    /// Zahl der Rahmen mit richtiger Pruefsumme / mit falscher.
    int framesGood() const { return m_gut; }
    int framesBad()  const { return m_schlecht; }

signals:
    void frameDecoded(const Longpath::Ax25Frame& frame, const QByteArray& raw);

private:
    void bit(int nrziPegel);
    void hdlcBit(int b);
    void rahmenFertig();

    // Mischer.
    double m_phaseM{0.0}, m_phaseS{0.0};
    static constexpr int kBitLen = 10;           // 12000 / 1200
    std::complex<double> m_ringM[kBitLen]{}, m_ringS[kBitLen]{};
    std::complex<double> m_sumM{0.0, 0.0}, m_sumS{0.0, 0.0};
    int m_ringPos{0};

    // Bittakt.
    double m_takt{0.0};
    int    m_letzteEntscheidung{0};

    // HDLC.
    int  m_vorigerPegel{0};
    quint8 m_schieber{0};
    int  m_einsen{0};
    bool m_imRahmen{false};
    QByteArray m_puffer;
    quint32 m_bitAkku{0};
    int  m_bitZahl{0};

    int m_gut{0};
    int m_schlecht{0};
};

} // namespace Longpath
