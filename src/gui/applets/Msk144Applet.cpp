// =================================================================
// src/gui/applets/Msk144Applet.cpp  (Longpath)
// =================================================================
//
// Warum hier nicht je Periode geräumt wird, und dass die Gestaltung
// noch aussteht: siehe Kopf von Msk144Applet.h.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-05 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include "Msk144Applet.h"

#include "core/AudioEngine.h"
#include "core/Msk144Pack77.h"
#include "core/audio/AudioTapRing.h"
#include "gui/StyleConstants.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#include "msk144_ldpc.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <vector>

namespace Longpath {

namespace {

/// Wie beim CW-Applet: eine Sekunde Stereo bei 48 kHz.
constexpr int kTapRingFloats = 48000;

/// Alle 50 ms nachschauen. Ein MSK144-Block ist 597 ms lang; die
/// Pumpe muss nur deutlich schneller sein als das, damit der Ring
/// nicht überläuft.
constexpr int kPumpIntervalMs = 50;

/// Wie viele Zeilen stehen bleiben. MSK144 kann an einem guten
/// Abend hunderte bringen; irgendwann muss es eine Grenze geben,
/// damit ein Dauerlauf nicht wächst.
constexpr int kMaxZeilen = 500;

enum Spalte {
    SpalteZeit = 0,
    SpalteDb,
    SpalteDt,
    SpalteFreq,
    SpalteNachricht,
    SpalteAnzahl
};

} // namespace

Msk144Applet::Msk144Applet(RadioModel* model, QWidget* parent)
    : AppletWidget(model, parent)
{
    // Die Kette: Pack-Schicht (ft8_lib) -> LDPC -> Dekoder -> Takt.
    m_pack = std::make_unique<Msk144Pack77>();
    m_ldpc = std::make_unique<::Msk144Ldpc>(true);   // true = dekodieren
    m_ldpc->setzePack(m_pack.get());

    m_decoder = std::make_unique<::Msk144Decoder>();
    m_decoder->setzeNachrichten(m_ldpc.get());

    m_strom = new Msk144Stream(this);
    m_strom->setzeDekoder(m_decoder.get());

    connect(m_strom, &Msk144Stream::zeileGefunden,
            this, &Msk144Applet::onZeile);
    connect(m_strom, &Msk144Stream::periodeVorbei,
            this, &Msk144Applet::onPeriodeVorbei);

    buildUI();

    m_tapRing = std::make_unique<AudioTapRing>(kTapRingFloats);

    m_pumpTimer = new QTimer(this);
    m_pumpTimer->setInterval(kPumpIntervalMs);
    connect(m_pumpTimer, &QTimer::timeout, this, [this]() {
        if (!m_tapRing || !m_strom) { return; }
        static thread_local std::vector<float> scratch;
        const int want = kTapRingFloats / 4;   // ~125 ms stereo
        if (int(scratch.size()) < want) { scratch.resize(size_t(want)); }
        const int got = m_tapRing->read(scratch.data(), want);
        if (got >= 2) {
            m_strom->feedAudio(scratch.data(), got / 2);
        }
    });
    m_pumpTimer->start();
}

Msk144Applet::~Msk144Applet()
{
    // Reihenfolge wie beim CW- und RTTY-Applet: erst die Pumpe, dann
    // der Abgriff, dann das Rechnende. Umgekehrt greift der Tonfaden
    // in einen Ring, den es nicht mehr gibt -- und das stürzt beim
    // Beenden ab, nicht im Betrieb (siehe
    // longpath-abbau-absturz-klasse).
    if (m_pumpTimer) { m_pumpTimer->stop(); }
    if (m_model && m_model->audioEngine()) {
        m_model->audioEngine()->setMsk144Tap(nullptr, -1);
    }
    if (m_strom) { m_strom->setzeDekoder(nullptr); }
}

void Msk144Applet::buildUI()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(6);

    // -- Zeile 1: Status ---------------------------------------------------
    auto* statusRow = new QHBoxLayout();
    m_status = new QLabel(tr("waiting"), this);
    m_status->setStyleSheet(QStringLiteral("QLabel { color: %1; font-size: 10px; }")
                                .arg(Style::kTextSecondary));
    statusRow->addWidget(m_status);
    statusRow->addStretch(1);
    root->addLayout(statusRow);

    // -- Zeile 2: die Tabelle ----------------------------------------------
    //
    // Die Spalten sind die, die WSJT-X für MSK144 zeigt: Zeit, dB,
    // DT, Frequenz, Nachricht. `feedback-n1mm-dxlog-als-massstab`
    // gilt fürs Logprogramm; für die Betriebsart ist WSJT-X der
    // Maßstab, weil die Gegenstation es benutzt.
    m_tabelle = new QTableWidget(0, SpalteAnzahl, this);
    m_tabelle->setHorizontalHeaderLabels(
        {tr("UTC"), tr("dB"), tr("DT"), tr("Hz"), tr("Message")});
    m_tabelle->verticalHeader()->setVisible(false);
    m_tabelle->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tabelle->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tabelle->setFont(Style::monoFont(font(), 11));
    m_tabelle->setMinimumHeight(120);
    m_tabelle->horizontalHeader()->setSectionResizeMode(
        SpalteNachricht, QHeaderView::Stretch);
    m_tabelle->setStyleSheet(QStringLiteral(
        "QTableWidget { background: %1; color: %2; border: 1px solid %3;"
        " gridline-color: %3; }")
        .arg(Style::kInsetBg, Style::kTextPrimary, Style::kInsetBorder));
    root->addWidget(m_tabelle);

    // -- Zeile 3: Knöpfe ---------------------------------------------------
    auto* ctrlRow = new QHBoxLayout();
    ctrlRow->addStretch(1);
    m_leerenBtn = styledButton(QStringLiteral("Leeren"), 60);
    connect(m_leerenBtn, &QPushButton::clicked, this, [this]() {
        m_tabelle->setRowCount(0);
    });
    ctrlRow->addWidget(m_leerenBtn);
    root->addLayout(ctrlRow);
}

void Msk144Applet::setSlice(SliceModel* slice)
{
    if (m_slice == slice) { return; }
    m_slice = slice;
    updateAudioTap();
}

void Msk144Applet::updateAudioTap()
{
    if (!m_model || !m_model->audioEngine() || !m_tapRing) { return; }
    if (m_slice) {
        m_model->audioEngine()->setMsk144Tap(m_tapRing.get(),
                                             m_slice->sliceIndex());
    } else {
        m_model->audioEngine()->setMsk144Tap(nullptr, -1);
    }
}

void Msk144Applet::syncFromModel()
{
    setSlice(boundSlice());
}

int Msk144Applet::zeilenImFenster() const
{
    return m_tabelle ? m_tabelle->rowCount() : 0;
}

void Msk144Applet::onZeile(const Msk144Decode& zeile,
                           const QDateTime& periodenBeginn)
{
    if (!m_tabelle) { return; }

    // ── Nicht räumen, anhängen ─────────────────────────────────────
    //
    // Das ist der Unterschied zum FT8-Applet. Ein Burst, der um
    // 20:14:03,4 kam, ist nicht weniger wert, weil um 20:14:15 die
    // Periode zu Ende war. Siehe Kopf.
    const int r = m_tabelle->rowCount();
    m_tabelle->insertRow(r);

    // Die Zeit ist Periodenbeginn plus die Lage im Fenster -- bei
    // Meteorscatter ist genau diese Lage die halbe Information.
    const QDateTime wann =
        periodenBeginn.addMSecs(qint64(zeile.tSekunden * 1000.0));

    auto setze = [this, r](int spalte, const QString& text) {
        auto* item = new QTableWidgetItem(text);
        m_tabelle->setItem(r, spalte, item);
    };
    setze(SpalteZeit, wann.toString(QStringLiteral("hhmmss")));
    setze(SpalteDb, QString::number(zeile.snrDb));
    setze(SpalteDt, QString::number(zeile.tSekunden, 'f', 1));
    setze(SpalteFreq, QString::number(zeile.freqHz, 'f', 0));
    setze(SpalteNachricht, zeile.text);

    while (m_tabelle->rowCount() > kMaxZeilen) {
        m_tabelle->removeRow(0);
    }
    m_tabelle->scrollToBottom();

    m_periodenOhneFund = 0;
    if (m_status) {
        m_status->setText(tr("%1  %2 dB  %3 Hz")
                              .arg(zeile.text)
                              .arg(zeile.snrDb)
                              .arg(zeile.freqHz, 0, 'f', 0));
    }
}

void Msk144Applet::onPeriodeVorbei(const QDateTime& periodenBeginn, int funde)
{
    Q_UNUSED(periodenBeginn)
    if (!m_status) { return; }

    if (funde > 0) {
        m_periodenOhneFund = 0;
        return;
    }

    // Eine stille Periode wird gezählt und angezeigt. Das ist nicht
    // Zierde: ein toter Dekoder und ein stilles Band sehen sonst
    // gleich aus, und genau diese Verwechslung hat bei FT8 schon
    // Stunden gekostet (siehe Ft8Stream.h).
    ++m_periodenOhneFund;
    m_status->setText(tr("%n quiet period(s)", "", m_periodenOhneFund));
}

} // namespace Longpath
