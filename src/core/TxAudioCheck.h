#pragma once
// =================================================================
// src/core/TxAudioCheck.h  (Longpath)
// =================================================================
// TX Audio Check (2026-12-13): runs the microphone through the whole
// WDSP transmit chain without going on air, so Tools > Audio Chain shows
// the level after every stage while the operator speaks.
//
// Ported from NereusSDR AudioTools::setCheck [2026.12.1 291faa0bf]
// (src/models/AudioTools.cpp), reduced to the check itself: NereusSDR's
// "TX Audio Guards" that trim the chain automatically are NOT taken over
// (the operator rejected automatic transmit-tone changes), and there is
// no live listening path (removed from Voice Check at the operator's
// request on 2026-08-11) -- the pump runs, the monitor siphon stays shut.
//
// Safety: the radio write in TxChannel stays gated on m_running alone
// (TxChannel::writesToRadio, pinned by tst_tx_offair_monitor). This uses
// the VOX-listening pump, which never touches that gate, and blocks every
// key source in MoxController while it runs.
//
// Modification history (Longpath):
//   2026-12-13 — Ported from NereusSDR 2026.12.1 by Martin Fischer
//                 (OE5SOS), AI-assisted via Anthropic Claude Code.
//                 Two-minute limit and Flex refusal are Longpath additions.
// =================================================================

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>

namespace Longpath {

class RadioModel;
class TxChannel;
class MoxController;

class TxAudioCheck : public QObject {
    Q_OBJECT
public:
    static constexpr int kMaxDauerMs = 120000;

    explicit TxAudioCheck(RadioModel* model, QObject* parent = nullptr);
    ~TxAudioCheck() override;

    bool laeuft() const noexcept { return m_laeuft; }
    // Start: empty string on success, otherwise the reason it cannot start.
    QString starten();
    void beenden();

signals:
    void laeuftGeaendert(bool on);

private:
    QPointer<RadioModel> m_model;
    QPointer<TxChannel> m_kanal;
    QPointer<MoxController> m_sperre;
    QTimer m_frist;
    bool m_laeuft{false};
};

} // namespace Longpath
