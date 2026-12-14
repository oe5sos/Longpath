// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - WsprDecoderApplet. Siehe WsprDecoderApplet.h.

#include "WsprDecoderApplet.h"

#include "core/AppSettings.h"
#include "core/AudioEngine.h"
#include "core/WsprFrequenzen.h"
#include "core/WsprStream.h"
#include "core/audio/AudioTapRing.h"
#include "gui/HGauge.h"
#include "gui/StyleConstants.h"
#include "gui/widgets/FlowLayout.h"
#include "models/Band.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#include <QHeaderView>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <vector>

namespace Longpath {
namespace {

// Eine Sekunde Stereo bei 48 kHz, reichlich fuer einen 100-ms-Takt.
constexpr int kTapRingFloats  = 96000;
constexpr int kPumpIntervalMs = 100;
// So viele Zeilen behaelt die Liste; aeltere fliegen hinten heraus.
constexpr int kMaxZeilen = 500;

constexpr auto kTiefKey = "Wspr/Deep";
constexpr auto kMeldeKey = "Wspr/ReportToWsprnet";

} // namespace

WsprDecoderApplet::WsprDecoderApplet(RadioModel* model, QWidget* parent)
    : AppletWidget(model, parent)
{
    buildUI();

    m_stream = new WsprStream(this);
    connect(m_stream, &WsprStream::slotReady, this,
            &WsprDecoderApplet::onSlotReady);
    connect(m_stream, &WsprStream::slotVerworfen, this,
            [this](const QDateTime&, const QString& grund) {
        m_letzteMeldung = tr("Window skipped: %1").arg(grund);
        aktualisiereStatus();
    });

    m_decoder = new WsprDecoder(this);
    m_decoder->setDeep(AppSettings::instance()
        .value(QString::fromLatin1(kTiefKey), QStringLiteral("False"))
        .toString() == QStringLiteral("True"));
    m_tiefKnopf->setChecked(AppSettings::instance()
        .value(QString::fromLatin1(kTiefKey), QStringLiteral("False"))
        .toString() == QStringLiteral("True"));
    connect(m_decoder, &WsprDecoder::decoded, this,
            &WsprDecoderApplet::onDecoded);
    connect(m_decoder, &WsprDecoder::failed, this,
            [this](const QDateTime&, const QString& grund) {
        m_letzteMeldung = tr("Decoder error: %1").arg(grund);
        aktualisiereStatus();
    });

    initReceiverBinding();
    connect(this, &AppletWidget::boundSliceChanged, this,
            [this](SliceModel* s) { setSlice(s); });
    if (m_model) {
        connect(m_model, &RadioModel::sliceRemoved, this, [this](int index) {
            if (m_slice && m_slice->sliceIndex() == index) {
                setSlice(nullptr);
            }
        });
    }

    m_tapRing = std::make_unique<AudioTapRing>(kTapRingFloats);
    m_pumpTimer = new QTimer(this);
    m_pumpTimer->setInterval(kPumpIntervalMs);
    connect(m_pumpTimer, &QTimer::timeout, this, [this]() { pumpe(); });

    aktualisiereStatus();
}

WsprDecoderApplet::~WsprDecoderApplet()
{
    // Erst der Taktgeber, dann der Abgriff -- wie beim CW-Dekoder.
    if (m_pumpTimer) { m_pumpTimer->stop(); }
    if (m_model && m_model->audioEngine()) {
        m_model->audioEngine()->setWsprTap(nullptr, -1);
    }
}

void WsprDecoderApplet::buildUI()
{
    auto* root = new QVBoxLayout(this);

    auto* kopf = new FlowLayout(nullptr, 6, 4);
    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_status->setFont(Style::monoFont(font(), 11));
    m_status->setStyleSheet(QStringLiteral("color: %1;").arg(Style::kTextSecondary));
    m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_status->setMinimumWidth(120);
    kopf->addWidget(m_status);
    root->addLayout(kopf);

    m_fenster = new HGauge(this);
    m_fenster->setTitle(QStringLiteral("SLOT"));
    m_fenster->setRange(0.0, 1.0);
    m_fenster->setSizePolicy(QSizePolicy::Expanding, m_fenster->sizePolicy().verticalPolicy());
    root->addWidget(m_fenster);

    m_tabelle = new QTableWidget(0, 8, this);
    m_tabelle->setHorizontalHeaderLabels({tr("UTC"), tr("dB"), tr("DT"),
                                          tr("MHz"), tr("Drift"), tr("Call"),
                                          tr("Loc"), tr("dBm")});
    m_tabelle->verticalHeader()->setVisible(false);
    m_tabelle->setEditTriggers(QAbstractItemView::NoEditTriggers);
    // Keine Auswahl: ein Auswahl-Blau gibt es hier nicht (Hausstil), und
    // es gibt nichts, das eine Zeile ausloesen wuerde.
    m_tabelle->setSelectionMode(QAbstractItemView::NoSelection);
    m_tabelle->setFocusPolicy(Qt::NoFocus);
    m_tabelle->setShowGrid(false);
    m_tabelle->setFont(Style::monoFont(font(), 11));
    m_tabelle->setMinimumHeight(120);
    m_tabelle->horizontalHeader()->setStretchLastSection(true);
    // Die Ueberschrift links, wie die Zellen: sonst stand „dBm" mitten
    // in der gedehnten letzten Spalte, weit rechts von den Werten
    // (2026-12-13, am Bildschirm gesehen).
    m_tabelle->horizontalHeader()->setDefaultAlignment(
        Qt::AlignLeft | Qt::AlignVCenter);
    m_tabelle->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_tabelle->setStyleSheet(QStringLiteral(
        "QTableWidget { background: %1; color: %2; border: 1px solid %3; }"
        "QHeaderView::section { background: %1; color: %4; border: none; }")
        .arg(Style::kInsetBg, Style::kTextPrimary, Style::kInsetBorder,
             Style::kTextSecondary));
    root->addWidget(m_tabelle, 1);

    auto* knoepfe = new FlowLayout(nullptr, 6, 4);
    m_freqKnopf = styledButton(tr("WSPR freq"), 80);
    m_freqKnopf->setToolTip(tr(
        "Tune the receiver to the WSPR frequency of this band and set "
        "DIGU. Receive only — nothing is transmitted."));
    connect(m_freqKnopf, &QPushButton::clicked, this, [this]() {
        if (!aufWsprFrequenz()) {
            m_letzteMeldung = tr("There is no WSPR frequency on this band");
            aktualisiereStatus();
        }
    });
    knoepfe->addWidget(m_freqKnopf);

    m_tiefKnopf = blueToggle(tr("DEEP"), 56);
    m_tiefKnopf->setCheckable(true);
    m_tiefKnopf->setToolTip(tr(
        "Deeper search: finds a few weaker signals, takes longer."));
    connect(m_tiefKnopf, &QPushButton::toggled, this, [this](bool an) {
        if (m_decoder) { m_decoder->setDeep(an); }
        AppSettings::instance().setValue(QString::fromLatin1(kTiefKey),
            an ? QStringLiteral("True") : QStringLiteral("False"));
    });
    knoepfe->addWidget(m_tiefKnopf);

    m_meldeKnopf = blueToggle(tr("REPORT"), 64);
    m_meldeKnopf->setCheckable(true);
    m_meldeKnopf->setToolTip(tr(
        "Report what you hear to wsprnet.org. It appears there publicly,\n"
        "with your callsign and locator."));
    m_meldeKnopf->setChecked(AppSettings::instance()
        .value(QString::fromLatin1(kMeldeKey), QStringLiteral("False"))
        .toString() == QStringLiteral("True"));
    connect(m_meldeKnopf, &QPushButton::toggled, this, [](bool an) {
        AppSettings::instance().setValue(QString::fromLatin1(kMeldeKey),
            an ? QStringLiteral("True") : QStringLiteral("False"));
    });
    knoepfe->addWidget(m_meldeKnopf);

    m_leerKnopf = styledButton(tr("Clear"), 56);
    connect(m_leerKnopf, &QPushButton::clicked, this,
            [this]() { m_tabelle->setRowCount(0); aktualisiereStatus(); });
    knoepfe->addWidget(m_leerKnopf);

    m_zaehler = new QLabel(this);
    m_zaehler->setFont(Style::monoFont(font(), 11));
    m_zaehler->setStyleSheet(QStringLiteral("color: %1;").arg(Style::kTextSecondary));
    knoepfe->addWidget(m_zaehler);
    root->addLayout(knoepfe);

    if (!WsprDecoder::available()) {
        m_tabelle->setEnabled(false);
        m_freqKnopf->setEnabled(false);
        m_tiefKnopf->setEnabled(false);
        m_meldeKnopf->setEnabled(false);
    }
}

void WsprDecoderApplet::syncFromModel()
{
    setSlice(boundSlice());
}

int WsprDecoderApplet::zeilen() const
{
    return m_tabelle ? m_tabelle->rowCount() : 0;
}

void WsprDecoderApplet::setSlice(SliceModel* slice)
{
    if (m_slice == slice) { return; }
    disconnect(m_freqConn);
    m_slice = slice;
    if (m_slice) {
        m_dialMhzFenster = m_slice->frequency() / 1.0e6;
        m_frequenzGeaendert = false;
        m_freqConn = connect(m_slice, &SliceModel::frequencyChanged, this,
                             [this](double) { m_frequenzGeaendert = true; });
    }
    if (m_stream) { m_stream->reset(); }
    updateAudioTap();
    aktualisiereStatus();
}

void WsprDecoderApplet::showEvent(QShowEvent* e)
{
    AppletWidget::showEvent(e);
    m_aktiv = true;
    updateAudioTap();
}

void WsprDecoderApplet::hideEvent(QHideEvent* e)
{
    AppletWidget::hideEvent(e);
    m_aktiv = false;
    updateAudioTap();
}

// Zugehoert wird nur, solange das Fenster zu sehen ist: ein Dekoder,
// den niemand sieht, soll nicht alle zwei Minuten rechnen.
void WsprDecoderApplet::updateAudioTap()
{
    const bool laufen = m_aktiv && m_slice && WsprDecoder::available();
    if (m_model && m_model->audioEngine() && m_tapRing) {
        if (laufen) {
            m_model->audioEngine()->setWsprTap(m_tapRing.get(), m_slice->sliceIndex());
        } else {
            m_model->audioEngine()->setWsprTap(nullptr, -1);
        }
    }
    if (m_pumpTimer) {
        if (laufen) {
            if (!m_pumpTimer->isActive()) {
                m_dialMhzFenster = m_slice->frequency() / 1.0e6;
                m_frequenzGeaendert = false;
                m_stream->reset();
                m_pumpTimer->start();
            }
        } else {
            m_pumpTimer->stop();
            if (m_stream) { m_stream->reset(); }
        }
    }
}

bool WsprDecoderApplet::modusPasst() const
{
    if (!m_slice) { return false; }
    const DSPMode m = m_slice->dspMode();
    return m == DSPMode::DIGU || m == DSPMode::USB;
}

void WsprDecoderApplet::pumpe()
{
    if (!m_stream || !m_tapRing) { return; }
    static thread_local std::vector<float> scratch;
    const int want = kTapRingFloats;
    if (static_cast<int>(scratch.size()) < want) { scratch.resize(want); }
    const int got = m_tapRing->read(scratch.data(), want);
    if (got >= 2) {
        m_stream->feedAudio(scratch.data(), got / 2);
    } else {
        m_stream->poll();
    }
    aktualisiereStatus();
}

void WsprDecoderApplet::onSlotReady(const QVector<float>& proben,
                                    const QDateTime& start)
{
    const double dial = m_dialMhzFenster;
    const bool geaendert = m_frequenzGeaendert;
    // Das naechste Fenster beginnt jetzt, auf der Frequenz, die gerade steht.
    m_dialMhzFenster = m_slice ? m_slice->frequency() / 1.0e6 : 0.0;
    m_frequenzGeaendert = false;

    if (geaendert) {
        m_letzteMeldung = tr("Frequency changed during the window — skipped");
    } else if (!modusPasst()) {
        m_letzteMeldung = tr("Set the mode to DIGU (or USB) to decode WSPR");
    } else if (dial <= 0.0) {
        m_letzteMeldung = tr("No receiver — skipped");
    } else if (!m_decoder->decode(proben, (m_dialMhzDekodiert = dial), start)) {
        m_letzteMeldung = tr("Decoder still busy — window skipped");
    } else {
        m_letzteMeldung = tr("Decoding %1 UTC …").arg(start.toString(QStringLiteral("HH:mm")));
    }
    aktualisiereStatus();
}

void WsprDecoderApplet::onDecoded(const QDateTime& start,
                                  const QVector<WsprSpot>& funde)
{
    // Oben die neuesten; innerhalb eines Fensters nach SNR.
    QVector<WsprSpot> sortiert = funde;
    std::sort(sortiert.begin(), sortiert.end(),
              [](const WsprSpot& a, const WsprSpot& b) { return a.snrDb < b.snrDb; });
    for (const WsprSpot& s : sortiert) {
        m_tabelle->insertRow(0);
        const QStringList z = {
            start.toUTC().toString(QStringLiteral("HH:mm")),
            QString::number(int(std::lround(s.snrDb))),
            QString::number(double(s.dtSec), 'f', 1),
            QString::number(s.freqMhz, 'f', 6),
            QString::number(s.driftHz),
            s.call,
            s.locator,
            s.powerDbm >= 0 ? QString::number(s.powerDbm) : QString()
        };
        for (int c = 0; c < z.size(); ++c) {
            auto* item = new QTableWidgetItem(z.at(c));
            item->setToolTip(s.message);
            m_tabelle->setItem(0, c, item);
        }
    }
    while (m_tabelle->rowCount() > kMaxZeilen) {
        m_tabelle->removeRow(m_tabelle->rowCount() - 1);
    }
    emit fensterDekodiert(start, funde);
    m_letzteMeldung = funde.isEmpty()
        ? tr("%1 UTC: nothing heard").arg(start.toString(QStringLiteral("HH:mm")))
        : tr("%1 UTC: %2 heard").arg(start.toString(QStringLiteral("HH:mm")))
              .arg(funde.size());
    aktualisiereStatus();
    melde(funde);
}

void WsprDecoderApplet::setzeSchalter(const QString& name, bool an)
{
    QPushButton* k = name == QStringLiteral("deep") ? m_tiefKnopf
                   : name == QStringLiteral("report") ? m_meldeKnopf : nullptr;
    if (k) { k->setChecked(an); }
}

void WsprDecoderApplet::melde(const QVector<WsprSpot>& funde)
{
    if (!m_meldeKnopf->isChecked() || funde.isEmpty()) { return; }
    const QString ruf = AppSettings::stationCallsign();
    const QString loc = AppSettings::stationGridSquare();
    if (ruf.isEmpty() || loc.isEmpty()) {
        m_letzteMeldung = tr("Not reported: callsign or locator missing");
        aktualisiereStatus();
        return;
    }
    if (!m_netz) { m_netz = new QNetworkAccessManager(this); }
    for (const WsprSpot& fund : funde) {
        const QUrl url = wsprNetMeldung(
            fund, m_dialMhzDekodiert, ruf, loc,
            QStringLiteral("Longpath %1").arg(QStringLiteral(LONGPATH_VERSION)),
            m_meldeZiel);
        if (url.isEmpty()) { continue; }
        QNetworkRequest anfrage(url);
        anfrage.setTransferTimeout(15000);
        QNetworkReply* antwort = m_netz->get(anfrage);
        connect(antwort, &QNetworkReply::finished, this, [this, antwort]() {
            antwort->deleteLater();
            if (antwort->error() != QNetworkReply::NoError) {
                m_letzteMeldung = tr("wsprnet.org: %1").arg(antwort->errorString());
                aktualisiereStatus();
            }
        });
    }
}

void WsprDecoderApplet::aktualisiereStatus()
{
    if (!m_status) { return; }
    QString text;
    if (!WsprDecoder::available()) {
        text = tr("WSPR is not built into this version");
    } else if (!m_slice) {
        text = tr("No receiver");
    } else if (!m_letzteMeldung.isEmpty()) {
        text = m_letzteMeldung;
    } else if (!modusPasst()) {
        text = tr("Set the mode to DIGU (or USB) to decode WSPR");
    } else if (!WsprFrequenzen::stehtAufWspr(qint64(m_slice->frequency()))) {
        text = tr("Not on a WSPR frequency — press WSPR freq");
    } else {
        text = tr("Listening — a window ends every two minutes");
    }
    m_status->setText(text);
    emit statusGezeigt(text);
    m_zaehler->setText(tr("%1 spots").arg(zeilen()));

    const double p = m_stream ? m_stream->fortschritt() : -1.0;
    if (m_fenster) {
        m_fenster->setValue(p < 0.0 ? 0.0 : p);
    }
}

bool WsprDecoderApplet::aufWsprFrequenz()
{
    if (!m_slice) { return false; }
    const Band band = bandFromFrequency(m_slice->frequency());
    const qint64 dial = WsprFrequenzen::dialFuerBand(band);
    if (dial <= 0) { return false; }
    // Nur Empfang: Betriebsart und Frequenz, nichts wird getastet.
    m_slice->setDspMode(DSPMode::DIGU);
    m_slice->setFrequency(double(dial));
    m_letzteMeldung.clear();
    aktualisiereStatus();
    return true;
}

} // namespace Longpath
