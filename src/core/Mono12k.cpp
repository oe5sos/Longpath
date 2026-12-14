// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - Mono12k. Siehe Mono12k.h.

#include "core/Mono12k.h"

#include "core/Resampler.h"

#include <algorithm>

namespace Longpath {
namespace {
constexpr double kQuellRate = 48000.0;   // wie der CW-Abgriff
constexpr int    kBlock     = 4096;
} // namespace

Mono12k::Mono12k()
    : m_umtaster(std::make_unique<Resampler>(kQuellRate, double(kRate), kBlock))
{
}

Mono12k::~Mono12k() = default;

QVector<float> Mono12k::process(const float* interleavedStereo, int frames)
{
    QVector<float> aus;
    if (!interleavedStereo || frames <= 0) { return aus; }
    QVector<float> mono(frames);
    for (int i = 0; i < frames; ++i) {
        mono[i] = 0.5f * (interleavedStereo[2 * i] + interleavedStereo[2 * i + 1]);
    }
    aus.reserve(frames / 4 + 16);
    for (int pos = 0; pos < frames; pos += kBlock) {
        const int n = std::min(kBlock, frames - pos);
        QVector<float> teil(n + 16);
        const int geschrieben = m_umtaster->processInto(mono.constData() + pos, n,
                                                        teil.data(), teil.size());
        for (int i = 0; i < geschrieben; ++i) { aus.append(teil[i]); }
    }
    return aus;
}

void Mono12k::reset()
{
    m_umtaster = std::make_unique<Resampler>(kQuellRate, double(kRate), kBlock);
}

} // namespace Longpath
