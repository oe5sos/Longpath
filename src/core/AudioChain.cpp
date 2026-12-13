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
    // Die Flex rechnet die Sendekette im Geraet und meldet drei Stufen selbst.
    if (model->istFlexVerbunden()) {
        return ausFlex(model->mox(), model->flexTxPegel(QStringLiteral("MICPEAK")),
                       model->flexTxPegel(QStringLiteral("COMPPEAK")),
                       model->flexTxPegel(QStringLiteral("ALC")));
    }
    const bool check = model->txAudioCheck() && model->txAudioCheck()->laeuft();
    return lies(model->txChannel(), model->mox(), check);
}

AudioChainStand AudioChainStand::ausFlex(bool sendet, std::optional<double> mic,
                                         std::optional<double> comp, std::optional<double> alc)
{
    AudioChainStand s;
    s.flex = true;
    s.db.fill(std::numeric_limits<double>::quiet_NaN());
    s.lage = sendet ? Lage::Sendet : Lage::Ruhe;
    if (!sendet) { return s; }
    if (mic)  { s.db[0] = *mic; }
    if (comp) { s.db[4] = *comp; }
    if (alc)  { s.db[5] = *alc; }
    return s;
}

QString AudioChainStand::text(int stufe) const
{
    // Flex: EQ, Leveler und CFC meldet die Maschine nicht.
    if (flex && (stufe == 1 || stufe == 2 || stufe == 3)) {
        return QStringLiteral("not reported by the radio");
    }
    switch (lage) {
    case Lage::KeinKanal: return QStringLiteral("\u2014");
    case Lage::Ruhe:      return QStringLiteral("Idle");
    case Lage::Sendet:
    case Lage::Check:     break;
    }
    if (aus[size_t(stufe)]) { return QStringLiteral("Bypassed"); }
    const double v = db[size_t(stufe)];
    if (!std::isfinite(v)) { return QStringLiteral("—"); }
    // From AetherSDR MeterModel.cpp:39-44 [@d58e2b8a] — "The radio reports
    // COMPPEAK directly as the compression amount."
    if (flex && stufe == 4) {
        return QStringLiteral("%1 dB compression").arg(std::fabs(v), 0, 'f', 1);
    }
    return QStringLiteral("%1 dBFS%2").arg(v, 0, 'f', 1)
        .arg(ueber(stufe) ? QStringLiteral("  OVER") : QString());
}

bool AudioChainStand::ueber(int stufe) const
{
    if (lage != Lage::Sendet && lage != Lage::Check) { return false; }
    if (aus[size_t(stufe)]) { return false; }
    if (flex && stufe == 4) { return false; }
    const double v = db[size_t(stufe)];
    return std::isfinite(v) && v >= 0.0;
}

} // namespace Longpath
