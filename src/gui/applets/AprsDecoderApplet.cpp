// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - AprsDecoderApplet. Siehe AprsDecoderApplet.h.

#include "AprsDecoderApplet.h"

#include "core/AprsDecoder.h"
#include "core/AudioEngine.h"
#include "core/Mono12k.h"
#include "core/audio/AudioTapRing.h"
#include "gui/StyleConstants.h"
#include "gui/widgets/FlowLayout.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#include <QDateTime>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <vector>

namespace Longpath {
namespace {
constexpr int kTapRingFloats  = 96000;
constexpr int kPumpIntervalMs = 50;
constexpr int kMaxZeilen      = 500;
} // namespace

AprsDecoderApplet::AprsDecoderApplet(RadioModel* model, QWidget* parent)
    : AppletWidget(model, parent)
{
    buildUI();

    m_mono = std::make_unique<Mono12k>();
    m_decoder = new AprsDecoder(this);
    connect(m_decoder, &AprsDecoder::frameDecoded, this,
            [this](const Ax25Frame& f, const QByteArray&) { zeigeRahmen(f); });

    initReceiverBinding();
    connect(this, &AppletWidget::boundSliceChanged, this,
            [this](SliceModel* s) { setSlice(s); });
    if (m_model) {
        connect(m_model, &RadioModel::sliceRemoved, this, [this](int index) {
            if (m_slice && m_slice->sliceIndex() == index) { setSlice(nullptr); }
        });
    }

    m_tapRing = std::make_unique<AudioTapRing>(kTapRingFloats);
    m_pumpTimer = new QTimer(this);
    m_pumpTimer->setInterval(kPumpIntervalMs);
    connect(m_pumpTimer, &QTimer::timeout, this, [this]() { pumpe(); });

    aktualisiereStatus();
}

AprsDecoderApplet::~AprsDecoderApplet()
{
    if (m_pumpTimer) { m_pumpTimer->stop(); }
    if (m_model && m_model->audioEngine()) {
        m_model->audioEngine()->setAprsTap(nullptr, -1);
    }
}

void AprsDecoderApplet::buildUI()
{
    auto* root = new QVBoxLayout(this);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_status->setFont(Style::monoFont(font(), 11));
    m_status->setStyleSheet(QStringLiteral("color: %1;").arg(Style::kTextSecondary));
    m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_status->setMinimumWidth(120);
    root->addWidget(m_status);

    m_tabelle = new QTableWidget(0, 5, this);
    m_tabelle->setHorizontalHeaderLabels({tr("UTC"), tr("From"), tr("To"),
                                          tr("Path"), tr("Info")});
    m_tabelle->verticalHeader()->setVisible(false);
    m_tabelle->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tabelle->setSelectionMode(QAbstractItemView::NoSelection);
    m_tabelle->setFocusPolicy(Qt::NoFocus);
    m_tabelle->setShowGrid(false);
    m_tabelle->setFont(Style::monoFont(font(), 11));
    m_tabelle->setMinimumHeight(120);
    m_tabelle->horizontalHeader()->setStretchLastSection(true);
    m_tabelle->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_tabelle->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_tabelle->setStyleSheet(QStringLiteral(
        "QTableWidget { background: %1; color: %2; border: 1px solid %3; }"
        "QHeaderView::section { background: %1; color: %4; border: none; }")
        .arg(Style::kInsetBg, Style::kTextPrimary, Style::kInsetBorder,
             Style::kTextSecondary));
    root->addWidget(m_tabelle, 1);

    auto* knoepfe = new FlowLayout(nullptr, 6, 4);
    m_leerKnopf = styledButton(tr("Clear"), 56);
    connect(m_leerKnopf, &QPushButton::clicked, this,
            [this]() { m_tabelle->setRowCount(0); });
    knoepfe->addWidget(m_leerKnopf);
    root->addLayout(knoepfe);
}

void AprsDecoderApplet::syncFromModel()
{
    setSlice(boundSlice());
}

void AprsDecoderApplet::setSlice(SliceModel* slice)
{
    if (m_slice == slice) { return; }
    m_slice = slice;
    if (m_decoder) { m_decoder->reset(); }
    if (m_mono) { m_mono->reset(); }
    updateAudioTap();
    aktualisiereStatus();
}

void AprsDecoderApplet::showEvent(QShowEvent* e)
{
    AppletWidget::showEvent(e);
    m_aktiv = true;
    updateAudioTap();
}

void AprsDecoderApplet::hideEvent(QHideEvent* e)
{
    AppletWidget::hideEvent(e);
    m_aktiv = false;
    updateAudioTap();
}

void AprsDecoderApplet::updateAudioTap()
{
    const bool laufen = m_aktiv && m_slice;
    if (m_model && m_model->audioEngine() && m_tapRing) {
        if (laufen) {
            m_model->audioEngine()->setAprsTap(m_tapRing.get(), m_slice->sliceIndex());
        } else {
            m_model->audioEngine()->setAprsTap(nullptr, -1);
        }
    }
    if (m_pumpTimer) {
        if (laufen) {
            if (!m_pumpTimer->isActive()) { m_pumpTimer->start(); }
        } else {
            m_pumpTimer->stop();
        }
    }
}

void AprsDecoderApplet::fuettere(const float* stereo, int frames)
{
    if (!m_mono || !m_decoder) { return; }
    const QVector<float> mono = m_mono->process(stereo, frames);
    if (!mono.isEmpty()) { m_decoder->feed(mono.constData(), int(mono.size())); }
}

void AprsDecoderApplet::pumpe()
{
    if (!m_tapRing) { return; }
    static thread_local std::vector<float> scratch;
    if (static_cast<int>(scratch.size()) < kTapRingFloats) {
        scratch.resize(kTapRingFloats);
    }
    const int got = m_tapRing->read(scratch.data(), kTapRingFloats);
    if (got >= 2) { fuettere(scratch.data(), got / 2); }
    aktualisiereStatus();
}

void AprsDecoderApplet::aktualisiereStatus()
{
    setzeStatusText();
    // Fuer die App (2026-12-13): nur melden, wenn sich die Zeile aendert.
    if (m_status && m_status->text() != m_gemeldeterStatus) {
        m_gemeldeterStatus = m_status->text();
        emit statusGezeigt(m_gemeldeterStatus);
    }
}

void AprsDecoderApplet::setzeStatusText()
{
    if (!m_status) { return; }
    if (!m_slice) {
        m_status->setText(tr("No receiver"));
        return;
    }
    const DSPMode m = m_slice->dspMode();
    if (m != DSPMode::FM && m != DSPMode::USB && m != DSPMode::DIGU) {
        m_status->setText(tr("Set the mode to FM (144.800 MHz in Europe) to decode packet"));
        return;
    }
    if (m_decoder) {
        m_status->setText(tr("Frames: %1 good, %2 bad CRC")
                              .arg(m_decoder->framesGood()).arg(m_decoder->framesBad()));
    }
}

void AprsDecoderApplet::zeigeRahmen(const Ax25Frame& f)
{
    const AprsInfo a = Ax25Aprs::parseAprs(f);
    QString info;
    if (a.hasPosition) {
        info = QStringLiteral("%1%2 %3%4")
                   .arg(std::abs(a.lat), 0, 'f', 4).arg(a.lat >= 0 ? QLatin1Char('N') : QLatin1Char('S'))
                   .arg(std::abs(a.lon), 0, 'f', 4).arg(a.lon >= 0 ? QLatin1Char('E') : QLatin1Char('W'));
        if (a.speedKnots > 0) {
            info += QStringLiteral(" %1 kn/%2°").arg(a.speedKnots).arg(a.course);
        }
        if (!a.text.isEmpty()) { info += QStringLiteral("  ") + a.text; }
    } else if (a.type == AprsInfo::Type::Message) {
        info = QStringLiteral("→ %1: %2").arg(a.addressee, a.text);
    } else if (!a.text.isEmpty()) {
        info = a.text;
    } else {
        info = QString::fromLatin1(f.info).simplified();
    }

    if (m_tabelle->rowCount() >= kMaxZeilen) { m_tabelle->removeRow(m_tabelle->rowCount() - 1); }
    m_tabelle->insertRow(0);
    const QStringList z = {
        QDateTime::currentDateTimeUtc().toString(QStringLiteral("HH:mm:ss")),
        f.source, f.dest, Ax25Aprs::pathText(f), info};
    for (int i = 0; i < z.size(); ++i) {
        m_tabelle->setItem(0, i, new QTableWidgetItem(z[i]));
    }
    emit rahmenGezeigt(z[0], z[1], z[2], z[3], z[4]);
}

} // namespace Longpath
