// no-port-check: Longpath-original.
// =================================================================
// src/gui/AudioChainFenster.cpp  (Longpath)
// =================================================================
// Modification history (Longpath):
//   2026-12-13 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include "gui/AudioChainFenster.h"

#include "core/AudioChain.h"
#include "core/TxAudioCheck.h"
#include "gui/StyleConstants.h"
#include "models/RadioModel.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>

#include <cmath>

namespace Longpath {

AudioChainFenster::AudioChainFenster(RadioModel* model, QWidget* parent)
    : QWidget(parent)
    , m_model(model)
{
    setWindowTitle(QStringLiteral("Audio Chain · Peak levels"));
    setObjectName(QStringLiteral("AudioChainFenster"));
    auto* col = new QVBoxLayout(this);
    col->setContentsMargins(14, 10, 14, 12);
    m_kopf = new QLabel(QStringLiteral("TX · after each stage"), this);
    m_kopf->setStyleSheet(QStringLiteral("QLabel { color: %1; font-weight: bold; }")
                              .arg(QString::fromLatin1(Style::kTextSecondary)));
    col->addWidget(m_kopf);
    auto* form = new QFormLayout;
    for (const QString& n : AudioChainStand::namen()) {
        auto* wert = new QLabel(QStringLiteral("—"), this);
        wert->setMinimumWidth(150);
        form->addRow(n, wert);
        m_werte.append(wert);
    }
    col->addLayout(form);
    auto* hinweis = new QLabel(QStringLiteral(
        "Read only. Values appear while transmitting or during the TX Audio Check; a stage that is off shows Bypassed."), this);
    hinweis->setWordWrap(true);
    hinweis->setStyleSheet(QStringLiteral("QLabel { color: %1; font-size: 11px; }")
                               .arg(QString::fromLatin1(Style::kTextSecondary)));
    col->addWidget(hinweis);

    // TX Audio Check (2026-12-13): Sendekette ohne Senden, Senden gesperrt.
    auto* zeile = new QHBoxLayout;
    m_check = new QPushButton(QStringLiteral("Start TX Audio Check"), this);
    m_check->setObjectName(QStringLiteral("btnTxAudioCheck"));
    m_check->setCheckable(true);
    m_check->setToolTip(QStringLiteral(
        "Runs your microphone through the transmit chain without going on air, "
        "so the levels above move while you speak. Transmitting is blocked "
        "while it runs; it stops by itself after two minutes."));
    zeile->addWidget(m_check);
    m_checkGrund = new QLabel(this);
    m_checkGrund->setWordWrap(true);
    m_checkGrund->setStyleSheet(QStringLiteral("QLabel { color: %1; font-size: 11px; }")
                                    .arg(QString::fromLatin1(Style::kAmberText)));
    zeile->addWidget(m_checkGrund, 1);
    col->addLayout(zeile);
    connect(m_check, &QPushButton::clicked, this, [this](bool an) {
        TxAudioCheck* c = m_model ? m_model->txAudioCheck() : nullptr;
        if (c == nullptr) { m_check->setChecked(false); return; }
        if (an) {
            const QString grund = c->starten();
            m_checkGrund->setText(grund.isEmpty() ? QString() : QStringLiteral("Cannot start: ") + grund);
        } else {
            c->beenden();
            m_checkGrund->clear();
        }
        checkKnopf();
    });
    if (m_model && m_model->txAudioCheck()) {
        connect(m_model->txAudioCheck(), &TxAudioCheck::laeuftGeaendert, this,
                [this](bool) { checkKnopf(); });
    }
    checkKnopf();

    m_takt.setInterval(200);
    connect(&m_takt, &QTimer::timeout, this, &AudioChainFenster::auffrischen);
    auffrischen();
}

void AudioChainFenster::checkKnopf()
{
    const bool laeuft = m_model && m_model->txAudioCheck() && m_model->txAudioCheck()->laeuft();
    m_check->setChecked(laeuft);
    m_check->setText(laeuft ? QStringLiteral("Stop TX Audio Check")
                            : QStringLiteral("Start TX Audio Check"));
    // An der Flex gibt es keinen Check: grau, der Grund steht im Tooltip.
    const bool flex = m_model && m_model->istFlexVerbunden();
    m_check->setEnabled(m_model && m_model->txAudioCheck() && !flex);
    if (flex) { m_checkGrund->setText(QStringLiteral("Not on the Flex; values appear while transmitting.")); }
}

void AudioChainFenster::auffrischen()
{
    const AudioChainStand s = AudioChainStand::lies(m_model.data());
    m_kopf->setText(s.lage == AudioChainStand::Lage::KeinKanal
                        ? QStringLiteral("No radio with a transmit chain to measure")
                    : s.flex ? QStringLiteral("TX \u00B7 as reported by the Flex")
                             : QStringLiteral("TX \u00B7 after each stage"));
    checkKnopf();
    for (int i = 0; i < m_werte.size(); ++i) {
        m_werte[i]->setText(s.text(i));
        const bool ueber = s.ueber(i);
        m_werte[i]->setStyleSheet(ueber
            ? QStringLiteral("QLabel { color: %1; }").arg(QString::fromLatin1(Style::kAmberText))
            : QString());
    }
}

QStringList AudioChainFenster::zeilenForTest() const
{
    QStringList z;
    for (QLabel* l : m_werte) { z << l->text(); }
    return z;
}

AudioChainFenster::~AudioChainFenster()
{
    // Der Check gehoert zu diesem Fenster: weg heisst aus.
    if (m_model && m_model->txAudioCheck()) { m_model->txAudioCheck()->beenden(); }
}

void AudioChainFenster::showEvent(QShowEvent* e)
{
    QWidget::showEvent(e);
    auffrischen();
    m_takt.start();
}

void AudioChainFenster::hideEvent(QHideEvent* e)
{
    m_takt.stop();
    // Der Check gehoert zu diesem Fenster: zu heisst aus.
    if (m_model && m_model->txAudioCheck()) { m_model->txAudioCheck()->beenden(); }
    QWidget::hideEvent(e);
}

} // namespace Longpath
