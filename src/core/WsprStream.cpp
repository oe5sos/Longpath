// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - WsprStream. Siehe WsprStream.h.

#include "core/WsprStream.h"

#include "core/Resampler.h"

#include <algorithm>

namespace Longpath {
namespace {
constexpr double kQuellRate = 48000.0;   // wie der CW-Abgriff
constexpr int    kBlock     = 4096;
constexpr qint64 kLueckeMs  = 1500;      // ab hier wird mit Stille aufgefuellt
} // namespace

WsprStream::WsprStream(QObject* parent)
    : QObject(parent),
      m_uhr([]() { return QDateTime::currentMSecsSinceEpoch(); }),
      m_umtaster(std::make_unique<Resampler>(kQuellRate, double(kSampleRate), kBlock))
{
}

WsprStream::~WsprStream() = default;

void WsprStream::setClock(std::function<qint64()> utcMs)
{
    if (utcMs) { m_uhr = std::move(utcMs); }
}

void WsprStream::reset()
{
    m_fenster.clear();
    m_beginnMs = -1;
    m_letzterTonMs = -1;
    m_gueltig = false;
}

double WsprStream::fortschritt() const
{
    if (m_beginnMs < 0) { return -1.0; }
    const double p = double(m_uhr() - m_beginnMs) / double(kSlotMs);
    return std::clamp(p, 0.0, 1.0);
}

int WsprStream::sekundenBisGrenze() const
{
    const qint64 jetzt = m_uhr();
    const qint64 rest = kSlotMs - (jetzt % kSlotMs);
    return int((rest + 999) / 1000);
}

void WsprStream::schliesse(qint64 neuerBeginn)
{
    const QDateTime start = QDateTime::fromMSecsSinceEpoch(m_beginnMs, Qt::UTC);
    if (m_gueltig && m_fenster.size() >= kMinSamples) {
        QVector<float> aus = m_fenster;
        aus.resize(kSlotSamples);      // zu kurz: mit Stille, zu lang: kuerzen
        // resize fuellt neue Stellen mit 0 (QVector<float> value-init).
        emit slotReady(aus, start);
    } else if (m_beginnMs >= 0) {
        emit slotVerworfen(start, m_gueltig
            ? QStringLiteral("window incomplete (%1 s of audio)")
                  .arg(m_fenster.size() / kSampleRate)
            : QStringLiteral("audio started too late in the window"));
    }
    m_fenster.clear();
    m_beginnMs = neuerBeginn;
    // Laeuft der Ton weiter, beginnt das neue Fenster sauber an der Grenze.
    m_gueltig = true;
}

void WsprStream::poll()
{
    if (m_beginnMs < 0) { return; }
    const qint64 beginn = (m_uhr() / kSlotMs) * kSlotMs;
    if (beginn != m_beginnMs) { schliesse(beginn); }
}

void WsprStream::feedAudio(const float* stereo, int frames)
{
    if (!stereo || frames <= 0) { return; }

    const qint64 jetzt = m_uhr();
    const qint64 beginn = (jetzt / kSlotMs) * kSlotMs;

    if (m_beginnMs < 0) {
        // Erster Ton: nur ein Fenster, das in den ersten Sekunden
        // begann, ist noch zu retten. Die Stille davor wird aufgefuellt,
        // damit der Zeitversatz stimmt.
        m_beginnMs = beginn;
        m_fenster.clear();
        m_fenster.reserve(kSlotSamples + kSampleRate * 8);
        const qint64 spaet = jetzt - beginn;
        m_gueltig = spaet <= kMaxSpaetMs;
        if (m_gueltig && spaet > 0) {
            m_fenster.fill(0.0f, int(spaet * kSampleRate / 1000));
        }
    } else if (beginn != m_beginnMs) {
        schliesse(beginn);
    }

    // Ton weg gewesen? Dann mit Stille auffuellen, damit der Platz im
    // Fenster zur Uhr passt.
    if (m_letzterTonMs >= 0 && m_gueltig && beginn == m_beginnMs) {
        const qint64 luecke = jetzt - m_letzterTonMs;
        if (luecke > kLueckeMs) {
            const int fehlt = int((luecke - kLueckeMs) * kSampleRate / 1000);
            const int platz = std::max(0, kSlotSamples - int(m_fenster.size()));
            m_fenster.insert(m_fenster.size(), std::min(fehlt, platz), 0.0f);
        }
    }
    m_letzterTonMs = jetzt;

    QVector<float> mono(frames);
    for (int i = 0; i < frames; ++i) {
        mono[i] = 0.5f * (stereo[2 * i] + stereo[2 * i + 1]);
    }
    for (int pos = 0; pos < frames; pos += kBlock) {
        const int n = std::min(kBlock, frames - pos);
        QVector<float> aus(n + 16);
        const int geschrieben = m_umtaster->processInto(mono.constData() + pos,
                                                        n, aus.data(),
                                                        int(aus.size()));
        // Nicht ueber 120 s wachsen lassen.
        const int platz = kSlotSamples + kSampleRate * 6 - int(m_fenster.size());
        for (int i = 0; i < geschrieben && i < platz; ++i) {
            m_fenster.append(aus[i]);
        }
    }
}

} // namespace Longpath
