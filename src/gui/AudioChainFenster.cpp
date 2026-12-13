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
#include "gui/StyleConstants.h"
#include "models/RadioModel.h"

#include <QFormLayout>
#include <QLabel>
#include <QVBoxLayout>

#include <cmath>

namespace Longpath {

AudioChainFenster::AudioChainFenster(RadioModel* model, QWidget* parent)
    : QDialog(parent)
    , m_model(model)
{
    setWindowTitle(QStringLiteral("Audio Chain · Peak levels"));
    setObjectName(QStringLiteral("AudioChainFenster"));
    auto* col = new QVBoxLayout(this);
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
        "Read only. Values appear while transmitting; a stage that is off shows Bypassed."), this);
    hinweis->setWordWrap(true);
    hinweis->setStyleSheet(QStringLiteral("QLabel { color: %1; font-size: 11px; }")
                               .arg(QString::fromLatin1(Style::kTextSecondary)));
    col->addWidget(hinweis);
    m_takt.setInterval(200);
    connect(&m_takt, &QTimer::timeout, this, &AudioChainFenster::auffrischen);
    auffrischen();
}

void AudioChainFenster::auffrischen()
{
    const AudioChainStand s = AudioChainStand::lies(m_model.data());
    for (int i = 0; i < m_werte.size(); ++i) {
        m_werte[i]->setText(s.text(i));
        const double v = s.db[size_t(i)];
        const bool ueber = s.lage == AudioChainStand::Lage::Sendet && std::isfinite(v) && v >= 0.0;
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

void AudioChainFenster::showEvent(QShowEvent* e)
{
    QDialog::showEvent(e);
    auffrischen();
    m_takt.start();
}

void AudioChainFenster::hideEvent(QHideEvent* e)
{
    m_takt.stop();
    QDialog::hideEvent(e);
}

} // namespace Longpath
