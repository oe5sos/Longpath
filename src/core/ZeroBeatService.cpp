// =================================================================
// src/core/ZeroBeatService.cpp  (Longpath)
// =================================================================
//
// Ported from Thetis [v2.10.3.15]:
//   Project Files/Source/Console/console.cs
//     btnZeroBeat_Click (36095-36182): the dial or RIT move (36174-36181)
//     zero_beat_rit / ZeroBeatRIT (12165-12170)
//   via NereusSDR @3343f8bcb (PR #858, Simo IU3QEZ, 2026-12-07/08).
//
// Original licence from the Thetis source file is included below,
// verbatim, with // --- From [filename] --- marker per
// CLAUDE.md "Byte-for-byte headers and multi-file attribution".
//
// Siehe ZeroBeatService.h.
//
// Modification history (Longpath):
//   2026-12-13 — Reimplemented for Longpath by Martin Fischer (OE5SOS),
//                AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

// --- From console.cs ---
// Thetis is a C# implementation of a Software Defined Radio.
// Copyright (C) 2004-2009  FlexRadio Systems
// Copyright (C) 2010-2020  Doug Wigley
// Credit is given to Sizenko Alexander of Style-7 (http://www.styleseven.com/) for the Digital-7 font.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
//
// You may contact us via email at: sales@flex-radio.com.
// Paper mail may be sent to:
//    FlexRadio Systems
//    8900 Marybank Dr.
//    Austin, TX 78750
//    USA
//
//=================================================================
// Modifications to support the Behringer Midi controllers
// by Chris Codella, W2PA, May 2017.  Indicated by //-W2PA comment lines.
// Modifications for using the new database import function.  W2PA, 29 May 2017
// Support QSK, possible with Protocol-2 firmware v1.7 (Orion-MkI and Orion-MkII), and later.  W2PA, 5 April 2019
// Modfied heavily - Copyright (C) 2019-2026 Richard Samphire (MW0LGE)
// ApacheLabs G2E support added throughout Thetis in various files, all changes marked  //N1GP G2E added
//
//============================================================================================//
// Dual-Licensing Statement (Applies Only to Author's Contributions, Richard Samphire MW0LGE) //
// ------------------------------------------------------------------------------------------ //
// For any code originally written by Richard Samphire MW0LGE, or for any modifications       //
// made by him, the copyright holder for those portions (Richard Samphire) reserves the       //
// right to use, license, and distribute such code under different terms, including           //
// closed-source and proprietary licences, in addition to the GNU General Public License      //
// granted above. Nothing in this statement restricts any rights granted to recipients under  //
// the GNU GPL. Code contributed by others (not Richard Samphire) remains licensed under      //
// its original terms and is not affected by this dual-licensing statement in any way.        //
// Richard Samphire can be reached by email at :  mw0lge@grange-lane.co.uk                    //
//============================================================================================//
//
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Final modifictions by MW0LGE Richard Samphire - 19th April 2026
// Nothing further added by him after this date, and his repo is now in archive https://github.com/ramdor/Thetis
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Migrated to VS2026 - 18/12/25 MW0LGE v2.10.3.12

#include "core/ZeroBeatService.h"

#include "core/AppSettings.h"
#include "core/AudioEngine.h"
#include "core/Mono12k.h"
#include "core/WdspTypes.h"
#include "core/ZeroBeat.h"
#include "core/audio/AudioTapRing.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#include <cmath>
#include <complex>
#include <vector>

namespace Longpath {

namespace {

constexpr int kRingFloats = 96000;   // 1 s Stereo bei 48 kHz
constexpr double kRate = 12000.0;
constexpr double kPi = 3.14159265358979323846;

// Radix-2-FFT an Ort und Stelle (n Zweierpotenz).
void fft(std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) { j ^= bit; }
        j ^= bit;
        if (i < j) { std::swap(a[i], a[j]); }
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double w = -2.0 * kPi / double(len);
        const std::complex<double> wl(std::cos(w), std::sin(w));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> u(1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k) {
                const std::complex<double> x = a[i + k];
                const std::complex<double> y = a[i + k + len / 2] * u;
                a[i + k] = x + y;
                a[i + k + len / 2] = x - y;
                u *= wl;
            }
        }
    }
}

} // namespace

ZeroBeatService::ZeroBeatService(RadioModel* model, QObject* parent)
    : QObject(parent)
    , m_model(model)
    , m_ring(std::make_unique<AudioTapRing>(kRingFloats))
    , m_mono(std::make_unique<Mono12k>())
{
    m_pumpe.setInterval(50);
    connect(&m_pumpe, &QTimer::timeout, this, &ZeroBeatService::pumpe);
    m_zeit.setSingleShot(true);
    m_zeit.setInterval(kTimeoutMs);
    connect(&m_zeit, &QTimer::timeout, this, [this]() {
        // Zu wenig Ton in der Zeit: mit dem auswerten, was da ist.
        if (m_fenster > 0) { auswerten(); } else { ende(false, 0); }
    });
}

ZeroBeatService::~ZeroBeatService()
{
    if (m_busy && m_model && m_model->audioEngine()) {
        m_model->audioEngine()->setZeroBeatTap(nullptr, -1);
    }
}

QString ZeroBeatService::request(SliceModel* slice)
{
    if (m_busy) { return tr("Zero beat is already measuring"); }
    if (!slice) { return tr("No receiver"); }
    const DSPMode m = slice->dspMode();
    if (m == DSPMode::AM || m == DSPMode::SAM || m == DSPMode::FM) {
        return tr("Zero beat works in CW, SSB and DIGI (the AM/FM carrier is not in the audio)");
    }
    m_slice = slice;
    m_sliceIndex = slice->sliceIndex();
    m_busy = true;
    m_ton.clear();
    m_summe.fill(0.0, kFftSize / 2 + 1);
    m_fenster = 0;
    m_mono->reset();
    if (m_model && m_model->audioEngine()) {
        m_ring->resize(kRingFloats);
        m_model->audioEngine()->setZeroBeatTap(m_ring.get(), m_sliceIndex);
        m_pumpe.start();
    }
    m_zeit.start();
    return {};
}

void ZeroBeatService::pumpe()
{
    static thread_local std::vector<float> stereo;
    if (int(stereo.size()) < kRingFloats) { stereo.resize(kRingFloats); }
    const int got = m_ring->read(stereo.data(), kRingFloats);
    if (got < 2) { return; }
    const QVector<float> mono = m_mono->process(stereo.data(), got / 2);
    if (!mono.isEmpty()) { fuettere(mono.constData(), int(mono.size())); }
}

void ZeroBeatService::fuettere(const float* mono, int n)
{
    if (!m_busy) { return; }
    for (int i = 0; i < n; ++i) { m_ton.push_back(mono[i]); }
    // Fenster abarbeiten, sobald genug Ton da ist.
    while (m_fenster < kAverageFrames && m_ton.size() >= kFftSize) {
        std::vector<std::complex<double>> a(kFftSize);
        for (int i = 0; i < kFftSize; ++i) {
            const double hann = 0.5 - 0.5 * std::cos(2.0 * kPi * i / (kFftSize - 1));
            a[i] = std::complex<double>(double(m_ton[i]) * hann, 0.0);
        }
        fft(a);
        for (int k = 0; k <= kFftSize / 2; ++k) { m_summe[k] += std::norm(a[k]); }
        ++m_fenster;
        m_ton.remove(0, kHop);
    }
    if (m_fenster >= kAverageFrames) { auswerten(); }
}

bool ZeroBeatService::rechne(const QVector<double>& ton, int dspMode,
                             int filterLowHz, int filterHighHz, int cwPitchHz,
                             int* deltaHz)
{
    const int halb = kFftSize / 2;
    if (ton.size() != halb + 1) { return false; }
    // Gespiegeltes Bild, 0 Hz in der Mitte: rechts das obere Seitenband
    // (+f), links das untere (-f). Der Filter der Scheibe waehlt die Seite.
    QVector<float> bild(kFftSize, 0.0f);
    for (int k = 0; k < halb; ++k) { bild[halb + k] = float(ton[k]); }
    for (int k = 1; k <= halb; ++k) { bild[halb - k] = float(ton[k]); }
    const double hzJeBin = kRate / double(kFftSize);
    const std::optional<int> spitze =
        ZeroBeat::findPeakHz(bild, hzJeBin, halb, filterLowHz, filterHighHz);
    if (!spitze) { return false; }
    *deltaHz = ZeroBeat::deltaHz(static_cast<DSPMode>(dspMode), *spitze, cwPitchHz,
                                 filterLowHz, filterHighHz);
    return true;
}

void ZeroBeatService::auswerten()
{
    SliceModel* slice = m_slice.data();
    if (!slice || m_fenster <= 0) { ende(false, 0); return; }
    QVector<double> mittel(m_summe.size());
    for (int k = 0; k < m_summe.size(); ++k) { mittel[k] = m_summe[k] / double(m_fenster); }
    int delta = 0;
    if (!rechne(mittel, int(slice->dspMode()), slice->filterLow(), slice->filterHigh(),
                SliceModel::cwPitchHz(), &delta)) {
        ende(false, 0);
        return;
    }
    // Wie NereusSDR ZeroBeatService::searchAverage, dort aus
    // Thetis console.cs:36174-36181 [v2.10.3.15]:
    //   if (zero_beat_rit) { udRIT.Value += delta_hz; chkRIT.Checked = true; }
    //   else { VFOAFreq += delta_hz * 0.0000010; }
    const bool rit = AppSettings::instance()
                         .value(QLatin1String(kZeroBeatRitKey), QStringLiteral("False"))
                         .toString() == QStringLiteral("True");
    if (rit) {
        slice->setRitHz(slice->ritHz() + delta);
        slice->setRitEnabled(true);
    } else if (!slice->locked()) {
        slice->setFrequency(slice->frequency() + double(delta));
    }
    ende(true, delta);
}

void ZeroBeatService::ende(bool found, int deltaHz)
{
    m_pumpe.stop();
    m_zeit.stop();
    if (m_model && m_model->audioEngine()) {
        m_model->audioEngine()->setZeroBeatTap(nullptr, -1);
    }
    m_busy = false;
    m_ton.clear();
    m_fenster = 0;
    const int idx = m_sliceIndex;
    m_slice = nullptr;
    m_sliceIndex = -1;
    emit finished(idx, found, deltaHz);
}

} // namespace Longpath
