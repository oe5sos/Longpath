// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - PskDecoderApplet. Siehe PskDecoderApplet.h.

#include "PskDecoderApplet.h"

#include "core/AppSettings.h"
#include "core/AudioEngine.h"
#include "core/DigiFrequenzen.h"
#include "core/WsprFrequenzen.h"
#include "core/Mono12k.h"
#include "core/PskDecoder.h"
#include "core/PskSucher.h"
#include "core/audio/AudioTapRing.h"
#include "gui/StyleConstants.h"
#include "gui/widgets/FlowLayout.h"
#include "models/Band.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#include <QComboBox>
#include <QDateTime>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <vector>

namespace Longpath {
namespace {

constexpr int kTapRingFloats  = 96000;
constexpr int kPumpIntervalMs = 50;
constexpr int kMaxZeichen     = 20000;   // der Textpuffer waechst nicht ohne Grenze

constexpr auto kModusKey  = "Psk/Mode";
constexpr auto kTonKey    = "Psk/ToneHz";
constexpr auto kAfcKey    = "Psk/Afc";
constexpr auto kSperreKey = "Psk/Squelch";
constexpr auto kAutoKey   = "Psk/Auto";

// Automatische Suche (2026-12-13).
constexpr int    kPruefProben     = PskDecoder::kSampleRate / 2;  // alle 0,5 s
constexpr double kVersuchSek      = 4.0;   // so lange darf eine Spur einrasten
constexpr double kVerlorenSek     = 6.0;   // nach Verlust so lange warten
constexpr double kSperrfristSek   = 20.0;  // eine verworfene Spur ruht so lange
constexpr double kGleichHz        = 25.0;

// PSK31-Anruffrequenzen (USB-Traeger), die gebraeuchlichen Stellen je Band.
qint64 pskDial(Band b)
{
    switch (b) {
    case Band::Band160m: return 1'838'000;
    case Band::Band80m:  return 3'580'000;
    case Band::Band40m:  return 7'040'000;
    case Band::Band30m:  return 10'142'000;
    case Band::Band20m:  return 14'070'000;
    case Band::Band17m:  return 18'100'000;
    case Band::Band15m:  return 21'070'000;
    case Band::Band12m:  return 24'920'000;
    case Band::Band10m:  return 28'120'000;
    case Band::Band6m:   return 50'290'000;
    default:             return 0;
    }
}

} // namespace

PskDecoderApplet::PskDecoderApplet(RadioModel* model, QWidget* parent)
    : AppletWidget(model, parent)
{
    buildUI();

    m_mono = std::make_unique<Mono12k>();
    m_sucher = std::make_unique<PskSucher>();
    m_erstellt = QDateTime::currentMSecsSinceEpoch();
    m_decoder = new PskDecoder(this);
    connect(m_decoder, &PskDecoder::textDecoded, this, [this](const QString& t) {
        m_text->moveCursor(QTextCursor::End);
        m_text->insertPlainText(t);
        if (m_text->document()->characterCount() > kMaxZeichen) {
            QTextCursor c(m_text->document());
            c.movePosition(QTextCursor::Start);
            c.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor,
                           m_text->document()->characterCount() - kMaxZeichen);
            c.removeSelectedText();
        }
        m_text->moveCursor(QTextCursor::End);
        emit textGezeigt(t);
    });

    // Gespeichertes einlesen, dann erst verbinden (kein Rueckschreiben).
    auto& as = AppSettings::instance();
    m_modus->setCurrentIndex(as.value(QString::fromLatin1(kModusKey), QStringLiteral("0")).toInt() == 1 ? 1 : 0);
    m_ton->setValue(as.value(QString::fromLatin1(kTonKey), QStringLiteral("1000")).toInt());
    m_afcKnopf->setChecked(as.value(QString::fromLatin1(kAfcKey), QStringLiteral("True")).toString() != QStringLiteral("False"));
    m_sperre->setValue(as.value(QString::fromLatin1(kSperreKey), QStringLiteral("40")).toInt());
    m_autoKnopf->setChecked(as.value(QString::fromLatin1(kAutoKey), QStringLiteral("True")).toString() != QStringLiteral("False"));
    m_decoder->setMode(m_modus->currentIndex() == 1 ? PskDecoder::Mode::Psk63
                                                    : PskDecoder::Mode::Psk31);
    m_decoder->setCenterHz(m_ton->value());
    m_decoder->setAfc(m_afcKnopf->isChecked());
    m_decoder->setSquelch(m_sperre->value());

    connect(m_modus, &QComboBox::currentIndexChanged, this, [this](int i) {
        m_decoder->setMode(i == 1 ? PskDecoder::Mode::Psk63 : PskDecoder::Mode::Psk31);
        speichere();
    });
    connect(m_ton, &QSpinBox::valueChanged, this, [this](int hz) {
        m_decoder->setCenterHz(hz);
        m_seitSprungSek = 0.0;
        m_hatteSignal = false;
        speichere();
    });
    connect(m_afcKnopf, &QPushButton::toggled, this, [this](bool an) {
        m_decoder->setAfc(an);
        m_decoder->setCenterHz(m_ton->value());   // Nachfuehrung zurueck auf die Mitte
        speichere();
    });
    connect(m_autoKnopf, &QPushButton::toggled, this, [this](bool) {
        m_seitSprungSek = 0.0;
        m_versucht.clear();
        speichere();
        aktualisiereStatus();
    });
    connect(m_sperre, &QSlider::valueChanged, this, [this](int v) {
        m_decoder->setSquelch(v);
        speichere();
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

PskDecoderApplet::~PskDecoderApplet()
{
    if (m_pumpTimer) { m_pumpTimer->stop(); }
    if (m_model && m_model->audioEngine()) {
        m_model->audioEngine()->setPskTap(nullptr, -1);
    }
}

void PskDecoderApplet::buildUI()
{
    auto* root = new QVBoxLayout(this);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_status->setFont(Style::monoFont(font(), 11));
    m_status->setStyleSheet(QStringLiteral("color: %1;").arg(Style::kTextSecondary));
    m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_status->setMinimumWidth(120);
    root->addWidget(m_status);

    m_text = new QPlainTextEdit(this);
    m_text->setReadOnly(true);
    m_text->setFont(Style::monoFont(font(), 12));
    m_text->setMinimumHeight(110);
    m_text->setStyleSheet(QStringLiteral(
        "QPlainTextEdit { background: %1; color: %2; border: 1px solid %3; }")
        .arg(Style::kInsetBg, Style::kTextPrimary, Style::kInsetBorder));
    root->addWidget(m_text, 1);

    auto* knoepfe = new FlowLayout(nullptr, 6, 4);
    m_modus = new QComboBox(this);
    m_modus->addItem(QStringLiteral("PSK31"));
    m_modus->addItem(QStringLiteral("PSK63"));
    knoepfe->addWidget(m_modus);

    m_ton = new QSpinBox(this);
    m_ton->setRange(300, 3300);
    m_ton->setSingleStep(10);
    m_ton->setSuffix(QStringLiteral(" Hz"));
    m_ton->setToolTip(tr("Audio tone of the signal to decode (centre of the trace)."));
    knoepfe->addWidget(m_ton);

    m_autoKnopf = blueToggle(QStringLiteral("Auto"), 50);
    m_autoKnopf->setCheckable(true);
    m_autoKnopf->setToolTip(tr(
        "Finds the PSK traces in the passband by itself and moves on to the next "
        "one when a trace does not decode. Receive only."));
    knoepfe->addWidget(m_autoKnopf);

    m_afcKnopf = blueToggle(QStringLiteral("AFC"), 50);
    m_afcKnopf->setCheckable(true);
    m_afcKnopf->setToolTip(tr(
        "Follows a signal that is a few Hz off the chosen tone. Receive only."));
    knoepfe->addWidget(m_afcKnopf);

    auto* kasten = new QWidget(this);
    auto* reihe = new QHBoxLayout(kasten);
    reihe->setContentsMargins(0, 0, 0, 0);
    reihe->setSpacing(4);
    reihe->addWidget(new QLabel(tr("Squelch"), kasten));
    m_sperre = new QSlider(Qt::Horizontal, kasten);
    m_sperre->setRange(0, 100);
    m_sperre->setToolTip(tr(
        "Nothing is printed until a signal stands above the noise. 0 turns it off."));
    reihe->addWidget(m_sperre, 1);
    kasten->setMinimumWidth(150);
    knoepfe->addWidget(kasten);

    m_freqKnopf = styledButton(tr("PSK freq"), 72);
    m_freqKnopf->setToolTip(tr(
        "Tunes this receiver to the PSK31 frequency of its band in DIGU "
        "(14.070 on 20 m). Receive only, nothing is keyed."));
    connect(m_freqKnopf, &QPushButton::clicked, this, [this]() { aufPskFrequenz(); });
    knoepfe->addWidget(m_freqKnopf);

    m_leerKnopf = styledButton(tr("Clear"), 56);
    connect(m_leerKnopf, &QPushButton::clicked, this, [this]() { m_text->clear(); });
    knoepfe->addWidget(m_leerKnopf);
    root->addLayout(knoepfe);
}

void PskDecoderApplet::speichere()
{
    auto& as = AppSettings::instance();
    as.setValue(QString::fromLatin1(kModusKey), QString::number(m_modus->currentIndex()));
    as.setValue(QString::fromLatin1(kTonKey), QString::number(m_ton->value()));
    as.setValue(QString::fromLatin1(kAfcKey),
                m_afcKnopf->isChecked() ? QStringLiteral("True") : QStringLiteral("False"));
    as.setValue(QString::fromLatin1(kSperreKey), QString::number(m_sperre->value()));
    as.setValue(QString::fromLatin1(kAutoKey),
                m_autoKnopf->isChecked() ? QStringLiteral("True") : QStringLiteral("False"));
}

void PskDecoderApplet::syncFromModel()
{
    setSlice(boundSlice());
}

void PskDecoderApplet::setSlice(SliceModel* slice)
{
    if (m_slice == slice) { return; }
    m_slice = slice;
    if (m_decoder) { m_decoder->reset(); }
    if (m_mono) { m_mono->reset(); }
    if (m_sucher) { m_sucher->reset(); }
    m_versucht.clear();
    m_seitSprungSek = 0.0;
    disconnect(m_freqVerbindung);
    m_letztesBand = -1;
    if (m_slice) {
        m_letztesBand = int(bandFromFrequency(m_slice->frequency()));
        // Bandwechsel: auf die PSK-Stelle des neuen Bandes, ausser jemand
        // hat dort FT8/FT4/FT2/WSPR gewaehlt.
        m_freqVerbindung = connect(m_slice, &SliceModel::frequencyChanged, this, [this](double hz) {
            const int band = int(bandFromFrequency(hz));
            if (band == m_letztesBand) { return; }
            m_letztesBand = band;
            QTimer::singleShot(0, this, [this]() { folgeFrequenz(true); });
        });
    }
    updateAudioTap();
    aktualisiereStatus();
}

void PskDecoderApplet::showEvent(QShowEvent* e)
{
    AppletWidget::showEvent(e);
    m_aktiv = true;
    updateAudioTap();
    // Wer den PSK Decoder aufmacht, will PSK hoeren: auf die PSK-Stelle.
    // In den ersten Sekunden nach dem Start (ein Profil blendet ihn ein)
    // nur geschuetzt, sonst zoege er einen laufenden FT8-Betrieb weg.
    const bool beimStart = QDateTime::currentMSecsSinceEpoch() - m_erstellt < 15000;
    QTimer::singleShot(0, this, [this, beimStart]() { folgeFrequenz(beimStart); });
}

void PskDecoderApplet::folgeFrequenz(bool geschuetzt)
{
    if (!m_aktiv || !m_slice || !m_autoKnopf || !m_autoKnopf->isChecked()) { return; }
    const DSPMode m = m_slice->dspMode();
    if (m != DSPMode::DIGU && m != DSPMode::USB) { return; }
    const double hz = m_slice->frequency();
    const Band band = bandFromFrequency(hz);
    const qint64 dial = pskDial(band);
    if (dial <= 0) { return; }
    // Steht schon im PSK-Bereich (Stelle bis +3 kHz): nichts tun.
    if (hz >= dial - 500.0 && hz <= dial + 3000.0) { return; }
    if (geschuetzt) {
        using DigiFrequenzen::Digimodus;
        for (Digimodus d : {Digimodus::Ft8, Digimodus::Ft4, Digimodus::Ft2}) {
            const qint64 f = DigiFrequenzen::anruffrequenz(band, d);
            if (f > 0 && std::abs(hz - double(f)) < 3500.0) { return; }
        }
        const qint64 w = WsprFrequenzen::dialFuerBand(band);
        if (w > 0 && std::abs(hz - double(w)) < 3500.0) { return; }
    }
    aufPskFrequenz();
}

void PskDecoderApplet::hideEvent(QHideEvent* e)
{
    AppletWidget::hideEvent(e);
    m_aktiv = false;
    updateAudioTap();
}

// Zugehoert wird nur, solange das Fenster zu sehen ist.
void PskDecoderApplet::updateAudioTap()
{
    const bool laufen = m_aktiv && m_slice;
    if (m_model && m_model->audioEngine() && m_tapRing) {
        if (laufen) {
            m_model->audioEngine()->setPskTap(m_tapRing.get(), m_slice->sliceIndex());
        } else {
            m_model->audioEngine()->setPskTap(nullptr, -1);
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

void PskDecoderApplet::fuettere(const float* stereo, int frames)
{
    if (!m_mono || !m_decoder) { return; }
    const QVector<float> mono = m_mono->process(stereo, frames);
    if (mono.isEmpty()) { return; }
    // In Stuecken einer halben Sekunde: so sieht die Suche dieselbe
    // Zeitfolge, ob der Ton in 50-ms-Happen oder auf einmal kommt.
    int pos = 0;
    const int n = int(mono.size());
    while (pos < n) {
        const int stueck = int(std::min<qint64>(n - pos, kPruefProben - m_probenSeitPruefung));
        m_decoder->feed(mono.constData() + pos, stueck);
        if (m_sucher) { m_sucher->feed(mono.constData() + pos, stueck); }
        pos += stueck;
        m_probenSeitPruefung += stueck;
        if (m_probenSeitPruefung >= kPruefProben) {
            m_probenSeitPruefung = 0;
            pruefeSuche();
        }
    }
}

// Die Suche: haelt eine Spur, die einrastet; springt weiter, wenn eine
// Spur in kVersuchSek nicht einrastet oder ein Signal kVerlorenSek weg ist.
void PskDecoderApplet::pruefeSuche()
{
    const double dt = double(kPruefProben) / PskDecoder::kSampleRate;
    m_zeitSek += dt;
    m_seitSprungSek += dt;
    if (!m_sucher || !m_decoder) { return; }
    const double breite = m_decoder->mode() == PskDecoder::Mode::Psk63 ? 36.0 : 18.0;
    const QVector<double> kand = m_sucher->kandidaten(breite);
    m_spuren = int(kand.size());
    if (m_decoder->locked()) {
        m_hatteSignal = true;
        m_unverriegeltSek = 0.0;
        return;
    }
    m_unverriegeltSek += dt;
    if (!m_autoKnopf || !m_autoKnopf->isChecked()) { return; }
    if (m_seitSprungSek < kVersuchSek) { return; }
    if (m_hatteSignal && m_unverriegeltSek < kVerlorenSek) { return; }

    // Alte Versuche vergessen.
    for (int i = int(m_versucht.size()) - 1; i >= 0; --i) {
        if (m_zeitSek - m_versucht[i].second > kSperrfristSek) { m_versucht.removeAt(i); }
    }
    const double jetzt = m_decoder->centerHz();
    const auto versucht = [this](double hz) {
        for (const auto& v : std::as_const(m_versucht)) {
            if (std::abs(v.first - hz) < kGleichHz) { return true; }
        }
        return false;
    };
    // Die aktuelle Stelle gilt als versucht.
    if (!versucht(jetzt)) { m_versucht.append({jetzt, m_zeitSek}); }
    for (double hz : kand) {
        if (!versucht(hz)) { springeAuf(hz); return; }
    }
    // Alles schon versucht: von vorn, mit der staerksten Spur.
    if (!kand.isEmpty() && std::abs(kand.first() - jetzt) >= kGleichHz) {
        m_versucht.clear();
        springeAuf(kand.first());
    }
}

void PskDecoderApplet::springeAuf(double hz)
{
    m_versucht.append({hz, m_zeitSek});
    m_decoder->setCenterHz(hz);
    m_seitSprungSek = 0.0;
    m_hatteSignal = false;
    m_unverriegeltSek = 0.0;
    // Das Feld zeigt die neue Stelle; gespeichert wird sie nicht (sonst
    // schriebe die Suche jede halbe Sekunde die Einstellungen).
    const QSignalBlocker block(m_ton);
    m_ton->setValue(int(std::lround(hz)));
}

bool PskDecoderApplet::aufPskFrequenz()
{
    if (!m_slice) { return false; }
    const qint64 dial = pskDial(bandFromFrequency(m_slice->frequency()));
    if (dial <= 0) { return false; }
    // Nur Empfang: Betriebsart und Frequenz, nichts wird getastet.
    m_slice->setDspMode(DSPMode::DIGU);
    m_slice->setFrequency(double(dial));
    if (m_sucher) { m_sucher->reset(); }
    m_versucht.clear();
    m_seitSprungSek = kVersuchSek;   // sofort suchen, sobald Spuren da sind
    return true;
}

void PskDecoderApplet::pumpe()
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

void PskDecoderApplet::aktualisiereStatus()
{
    setzeStatusText();
    // Fuer die App (2026-12-13): nur melden, wenn sich die Zeile aendert.
    if (m_status && m_status->text() != m_gemeldeterStatus) {
        m_gemeldeterStatus = m_status->text();
        emit statusGezeigt(m_gemeldeterStatus);
    }
}

void PskDecoderApplet::setzeStatusText()
{
    if (!m_status) { return; }
    if (!m_slice) {
        m_status->setText(tr("No receiver"));
        return;
    }
    const DSPMode m = m_slice->dspMode();
    if (m != DSPMode::DIGU && m != DSPMode::USB) {
        m_status->setText(tr("Set the mode to DIGU (or USB) to decode PSK"));
        return;
    }
    if (m_decoder && m_decoder->locked()) {
        m_status->setText(tr("Signal at %1 Hz").arg(int(std::lround(m_decoder->trackedHz()))));
    } else if (m_autoKnopf && m_autoKnopf->isChecked()) {
        m_status->setText(m_spuren > 0
            ? tr("Searching … %1 traces, trying %2 Hz").arg(m_spuren)
                  .arg(int(std::lround(m_decoder ? m_decoder->centerHz() : 0.0)))
            : tr("Searching … no PSK trace in the passband"));
    } else {
        m_status->setText(tr("Listening …"));
    }
}

} // namespace Longpath
