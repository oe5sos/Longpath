// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - Mono12k: Stereo 48 kHz (so wie der Audio-Abgriff) -> Mono
// 12 kHz, fuer die Empfaenger, die auf 12 kHz rechnen (PSK, APRS, SSTV).
//
// Longpath-eigen; ein duenner Mantel um core/Resampler, derselbe Weg
// wie in Ft8Stream und WsprStream.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#pragma once

#include <QVector>

#include <memory>

namespace Longpath {

class Resampler;

class Mono12k {
public:
    static constexpr int kRate = 12000;

    Mono12k();
    ~Mono12k();

    /// `interleavedStereo` mit `frames` Bildern bei 48 kHz. Liefert die
    /// Mono-Proben bei 12 kHz, die dabei entstanden sind.
    QVector<float> process(const float* interleavedStereo, int frames);

    /// Verlauf des Umtasters vergessen (nach einer Luecke im Ton).
    void reset();

private:
    std::unique_ptr<Resampler> m_umtaster;
};

} // namespace Longpath
