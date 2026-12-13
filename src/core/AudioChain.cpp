// no-port-check: Longpath-original, siehe AudioChain.h.
// =================================================================
// src/core/AudioChain.cpp  (Longpath)
// =================================================================
// Modification history (Longpath):
//   2026-12-13 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include "core/AudioChain.h"

#include "core/TxAudioCheck.h"
#include "core/TxChannel.h"
#include "models/RadioModel.h"

#include <cmath>
#include <limits>

namespace Longpath {

QStringList AudioChainStand::namen()
{
    return {QStringLiteral("Microphone"), QStringLiteral("EQ"), QStringLiteral("Leveler"),
            QStringLiteral("CFC"), QStringLiteral("Compressor"), QStringLiteral("ALC")};
}

AudioChainStand AudioChainStand::lies(const TxChannel* tx, bool sendet, bool check)
{
    AudioChainStand s;
    s.db.fill(std::numeric_limits<double>::quiet_NaN());
    if (tx == nullptr) { return s; }
    s.lage = sendet ? Lage::Sendet : check ? Lage::Check : Lage::Ruhe;
    if (s.lage == Lage::Ruhe) { return s; }
    const std::array<float, kStufen> w{tx->getTxMicMeter(), tx->getEqMeter(),
                                       tx->getLvlrMeter(), tx->getCfcMeter(),
                                       tx->getCompMeter(), tx->getAlcMeter()};
    for (int i = 0; i < kStufen; ++i) {
        const float v = w[size_t(i)];
        if (v == TxChannel::kMeterUninitialisedSentinel) { continue; }
        // wdsp/meter.c: eine abgeschaltete Stufe meldet -400.
        if (v <= -399.0f) { s.aus[size_t(i)] = true; continue; }
        s.db[size_t(i)] = double(v);
    }
    return s;
}

AudioChainStand AudioChainStand::lies(RadioModel* model)
{
    if (model == nullptr) { return lies(static_cast<const TxChannel*>(nullptr), false); }
    // Die Flex rechnet die Sendekette im Geraet; ihre Stufen sieht Longpath nicht.
    if (model->istFlexVerbunden()) { return lies(static_cast<const TxChannel*>(nullptr), false); }
    const bool check = model->txAudioCheck() && model->txAudioCheck()->laeuft();
    return lies(model->txChannel(), model->mox(), check);
}

QString AudioChainStand::text(int stufe) const
{
    switch (lage) {
    case Lage::KeinKanal: return QStringLiteral("Not available on this radio");
    case Lage::Ruhe:      return QStringLiteral("Idle");
    case Lage::Sendet:
    case Lage::Check:     break;
    }
    if (aus[size_t(stufe)]) { return QStringLiteral("Bypassed"); }
    const double v = db[size_t(stufe)];
    if (!std::isfinite(v)) { return QStringLiteral("—"); }
    return QStringLiteral("%1 dBFS%2").arg(v, 0, 'f', 1)
        .arg(v >= 0.0 ? QStringLiteral("  OVER") : QString());
}

} // namespace Longpath
