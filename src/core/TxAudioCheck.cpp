// =================================================================
// src/core/TxAudioCheck.cpp  (Longpath)
// =================================================================
// Ported from NereusSDR AudioTools::setCheck [2026.12.1 291faa0bf].
// See TxAudioCheck.h for what was left out and why.
//
// Modification history (Longpath):
//   2026-12-13 — Ported from NereusSDR 2026.12.1 by Martin Fischer
//                 (OE5SOS), AI-assisted via Anthropic Claude Code.
// =================================================================

#include "core/TxAudioCheck.h"

#include "core/MoxController.h"
#include "core/TxChannel.h"
#include "models/RadioModel.h"
#include "models/TransmitModel.h"

namespace Longpath {

TxAudioCheck::TxAudioCheck(RadioModel* model, QObject* parent)
    : QObject(parent)
    , m_model(model)
{
    m_frist.setSingleShot(true);
    m_frist.setInterval(kMaxDauerMs);
    connect(&m_frist, &QTimer::timeout, this, &TxAudioCheck::beenden);
    if (model) {
        // NereusSDR: "if (enabled && checking()) { setCheck(false); }" on VOX,
        // and the check ends when the radio goes away.
        connect(&model->transmitModel(), &TransmitModel::voxEnabledChanged, this,
                [this](bool on) { if (on) { beenden(); } });
        connect(model, &RadioModel::connectionStateChanged, this,
                [this]() { if (m_model && !m_model->isConnected()) { beenden(); } });
    }
}

TxAudioCheck::~TxAudioCheck()
{
    beenden();
}

// From NereusSDR AudioTools::setCheck [2026.12.1 291faa0bf]:
//   if (!channel || !block || !m_model->isConnected() || m_model->isTransmitting()
//       || m_model->isTune() || m_model->transmitModel().voxEnabled()
//       || channel->isRunning() || ... || !block->setAudioCheckBlocked(true))
//       { return false; }
QString TxAudioCheck::starten()
{
    if (m_laeuft) { return {}; }
    RadioModel* m = m_model.data();
    // Die Flex zuerst: sie zaehlt nicht als isConnected() (eigener Weg),
    // und „no radio connected" waere an ihr falsch (am 2026-12-13 gesehen).
    if (m != nullptr && m->istFlexVerbunden()) { return QStringLiteral("not available on the Flex (its transmit chain runs in the radio)"); }
    if (m == nullptr || !m->isConnected()) { return QStringLiteral("no radio connected"); }
    TxChannel* ch = m->txChannel();
    MoxController* block = m->moxController();
    if (ch == nullptr || block == nullptr) { return QStringLiteral("no transmit channel"); }
    if (m->mox() || m->isTune()) { return QStringLiteral("stop transmitting first"); }
    if (m->transmitModel().voxEnabled()) { return QStringLiteral("turn VOX off first"); }
    if (ch->isRunning()) { return QStringLiteral("the transmit chain is busy"); }
    if (!block->setAudioCheckBlocked(true)) { return QStringLiteral("stop transmitting first"); }
    m_kanal = ch;
    m_sperre = block;
    QMetaObject::invokeMethod(ch, [ch = QPointer<TxChannel>(ch)] {
        if (ch) { ch->setVoxListening(true); }
    }, Qt::AutoConnection);
    m_laeuft = true;
    m_frist.start();
    emit laeuftGeaendert(true);
    return {};
}

void TxAudioCheck::beenden()
{
    if (!m_laeuft) { return; }
    m_laeuft = false;
    m_frist.stop();
    const bool vox = m_model && m_model->transmitModel().voxEnabled();
    if (m_kanal) {
        QMetaObject::invokeMethod(m_kanal, [ch = m_kanal, vox] {
            if (ch) { ch->setVoxListening(vox); }
        }, Qt::AutoConnection);
    }
    m_kanal.clear();
    if (m_sperre) { m_sperre->setAudioCheckBlocked(false); }
    m_sperre.clear();
    emit laeuftGeaendert(false);
}

} // namespace Longpath
