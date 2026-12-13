// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - SstvDecoderApplet. Siehe SstvDecoderApplet.h.

#include "SstvDecoderApplet.h"

#include "core/AppSettings.h"
#include "core/AudioEngine.h"
#include "core/Mono12k.h"
#include "core/SstvDecoder.h"
#include "core/audio/AudioTapRing.h"
#include "gui/StyleConstants.h"
#include "gui/widgets/FlowLayout.h"
#include "models/Band.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#include <QDateTime>
#include <QDir>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include <vector>

namespace Longpath {
namespace {
constexpr int kTapRingFloats  = 96000;
constexpr int kPumpIntervalMs = 50;
// Ein Bild, das nur einen kleinen Teil erreicht hat, ist Rauschen.
constexpr double kMinAnteilTeilbild = 0.15;

// SSTV-Anruffrequenzen (2026-12-13, „SSTV freq"): die gebraeuchlichen
// Stellen je Band; unter 10 MHz LSB, darueber USB.
struct SstvStelle { qint64 hz; DSPMode modus; };
SstvStelle sstvStelle(Band b)
{
    switch (b) {
    case Band::Band80m: return {3'735'000, DSPMode::LSB};
    case Band::Band40m: return {7'165'000, DSPMode::LSB};
    case Band::Band20m: return {14'230'000, DSPMode::USB};
    case Band::Band15m: return {21'340'000, DSPMode::USB};
    case Band::Band10m: return {28'680'000, DSPMode::USB};
    default:            return {0, DSPMode::USB};
    }
}
} // namespace

QString SstvDecoderApplet::bilderOrdner()
{
    return AppSettings::dataDir() + QStringLiteral("/sstv");
}

SstvDecoderApplet::SstvDecoderApplet(RadioModel* model, QWidget* parent)
    : AppletWidget(model, parent)
{
    buildUI();

    m_mono = std::make_unique<Mono12k>();
    m_decoder = new SstvDecoder(this);
    connect(m_decoder, &SstvDecoder::modeDetected, this,
            [this](const QString& name, int w, int h) {
        m_modus = name;
        m_zeilen = 0;
        m_bild = QImage(w, h, QImage::Format_RGB32);
        m_bild.fill(Qt::black);
        zeigeBild();
        aktualisiereStatus();
    });
    connect(m_decoder, &SstvDecoder::lineDecoded, this, [this](int row) {
        m_zeilen = row + 1;
        // Das Bild des Dekoders wird erst am Ende geliefert; zwischendurch
        // zeigen wir, was er bisher hat, nicht -- die Zeilenzahl genuegt
        // fuer den Fortschritt, das Bild folgt in imageFinished.
        aktualisiereStatus();
    });
    connect(m_decoder, &SstvDecoder::imageFinished, this,
            [this](const QImage& bild, const QString& modus, bool komplett) {
        m_bild = bild;
        m_modus = modus;
        zeigeBild();
        speichere(bild, modus, komplett);
        aktualisiereStatus();
        emit bildGezeigt(bild, modus, komplett);
    });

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

SstvDecoderApplet::~SstvDecoderApplet()
{
    if (m_pumpTimer) { m_pumpTimer->stop(); }
    if (m_model && m_model->audioEngine()) {
        m_model->audioEngine()->setSstvTap(nullptr, -1);
    }
}

void SstvDecoderApplet::buildUI()
{
    auto* root = new QVBoxLayout(this);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_status->setFont(Style::monoFont(font(), 11));
    m_status->setStyleSheet(QStringLiteral("color: %1;").arg(Style::kTextSecondary));
    m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_status->setMinimumWidth(120);
    root->addWidget(m_status);

    m_bildLabel = new QLabel(this);
    m_bildLabel->setAlignment(Qt::AlignCenter);
    m_bildLabel->setMinimumHeight(140);
    m_bildLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    m_bildLabel->setStyleSheet(QStringLiteral(
        "QLabel { background: %1; border: 1px solid %2; }")
        .arg(Style::kInsetBg, Style::kInsetBorder));
    root->addWidget(m_bildLabel, 1);

    auto* knoepfe = new FlowLayout(nullptr, 6, 4);
    m_leerKnopf = styledButton(tr("Clear"), 56);
    connect(m_leerKnopf, &QPushButton::clicked, this, [this]() {
        m_bild = QImage();
        m_zeilen = 0;
        zeigeBild();
        aktualisiereStatus();
    });
    knoepfe->addWidget(m_leerKnopf);

    m_freqKnopf = styledButton(tr("SSTV freq"), 76);
    m_freqKnopf->setToolTip(tr(
        "Tunes this receiver to the SSTV frequency of its band "
        "(14.230 USB on 20 m, 7.165 LSB on 40 m). Receive only, nothing is keyed."));
    connect(m_freqKnopf, &QPushButton::clicked, this, [this]() { aufSstvFrequenz(); });
    knoepfe->addWidget(m_freqKnopf);
    root->addLayout(knoepfe);
}

void SstvDecoderApplet::syncFromModel()
{
    setSlice(boundSlice());
}

void SstvDecoderApplet::setSlice(SliceModel* slice)
{
    if (m_slice == slice) { return; }
    m_slice = slice;
    if (m_decoder) { m_decoder->reset(); }
    if (m_mono) { m_mono->reset(); }
    updateAudioTap();
    aktualisiereStatus();
}

void SstvDecoderApplet::showEvent(QShowEvent* e)
{
    AppletWidget::showEvent(e);
    m_aktiv = true;
    updateAudioTap();
}

void SstvDecoderApplet::hideEvent(QHideEvent* e)
{
    AppletWidget::hideEvent(e);
    m_aktiv = false;
    updateAudioTap();
}

void SstvDecoderApplet::resizeEvent(QResizeEvent* e)
{
    AppletWidget::resizeEvent(e);
    zeigeBild();
}

void SstvDecoderApplet::updateAudioTap()
{
    const bool laufen = m_aktiv && m_slice;
    if (m_model && m_model->audioEngine() && m_tapRing) {
        if (laufen) {
            m_model->audioEngine()->setSstvTap(m_tapRing.get(), m_slice->sliceIndex());
        } else {
            m_model->audioEngine()->setSstvTap(nullptr, -1);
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

void SstvDecoderApplet::fuettere(const float* stereo, int frames)
{
    if (!m_mono || !m_decoder) { return; }
    const QVector<float> mono = m_mono->process(stereo, frames);
    if (!mono.isEmpty()) { m_decoder->feed(mono.constData(), int(mono.size())); }
}

void SstvDecoderApplet::pumpe()
{
    if (!m_tapRing) { return; }
    static thread_local std::vector<float> scratch;
    if (static_cast<int>(scratch.size()) < kTapRingFloats) {
        scratch.resize(kTapRingFloats);
    }
    const int got = m_tapRing->read(scratch.data(), kTapRingFloats);
    if (got >= 2) { fuettere(scratch.data(), got / 2); }
}

void SstvDecoderApplet::aktualisiereStatus()
{
    setzeStatusText();
    // Fuer die App (2026-12-13): nur melden, wenn sich die Zeile aendert.
    if (m_status && m_status->text() != m_gemeldeterStatus) {
        m_gemeldeterStatus = m_status->text();
        emit statusGezeigt(m_gemeldeterStatus);
    }
}

void SstvDecoderApplet::setzeStatusText()
{
    if (!m_status) { return; }
    if (!m_slice) {
        m_status->setText(tr("No receiver"));
        return;
    }
    const DSPMode m = m_slice->dspMode();
    if (m != DSPMode::USB && m != DSPMode::LSB && m != DSPMode::DIGU) {
        m_status->setText(tr("Set the mode to USB (14.230 MHz) to decode SSTV"));
        return;
    }
    if (m_decoder && m_decoder->receiving()) {
        m_status->setText(tr("%1 — line %2").arg(m_modus).arg(m_zeilen));
    } else if (!m_letzteDatei.isEmpty()) {
        m_status->setText(tr("%1 saved: %2").arg(m_modus, m_letzteDatei));
    } else {
        m_status->setText(tr("Listening for an SSTV header …"));
    }
}

void SstvDecoderApplet::zeigeBild()
{
    if (!m_bildLabel) { return; }
    if (m_bild.isNull()) { m_bildLabel->clear(); return; }
    const QSize ziel = m_bildLabel->size() - QSize(4, 4);
    m_bildLabel->setPixmap(QPixmap::fromImage(
        m_bild.scaled(ziel, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
}

void SstvDecoderApplet::speichere(const QImage& bild, const QString& modus, bool komplett)
{
    if (bild.isNull()) { return; }
    // Teilbilder nur, wenn sie ein Stueck weit gekommen sind.
    if (!komplett && m_zeilen < kMinAnteilTeilbild * bild.height()) { return; }
    QDir().mkpath(bilderOrdner());
    QString name = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss"))
                   + QLatin1Char('-') + QString(modus).replace(QLatin1Char(' '), QLatin1Char('_'));
    if (!komplett) { name += QStringLiteral("-partial"); }
    const QString pfad = bilderOrdner() + QLatin1Char('/') + name + QStringLiteral(".png");
    if (bild.save(pfad, "PNG")) { m_letzteDatei = pfad; }
}

bool SstvDecoderApplet::aufSstvFrequenz()
{
    if (!m_slice) { return false; }
    const SstvStelle s = sstvStelle(bandFromFrequency(m_slice->frequency()));
    if (s.hz <= 0) { return false; }
    // Nur Empfang: Betriebsart und Frequenz, nichts wird getastet.
    m_slice->setDspMode(s.modus);
    m_slice->setFrequency(double(s.hz));
    return true;
}

} // namespace Longpath
