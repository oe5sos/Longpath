// =================================================================
// src/gui/applets/RttyDecoderApplet.cpp  (Longpath)
// =================================================================
// Attribution: see RttyDecoderApplet.h -- structural derivative of
// AetherSDR's RTTY control set (GPLv3, Jeremy [KK7GWY] /
// ten9876/AetherSDR).
//
// Modification history (Longpath):
//   2026-09-06 -- Created alongside RttyDecoderApplet.h; see that
//                 file's own Modification history section for detail.
// =================================================================

#include "RttyDecoderApplet.h"
#include "gui/HGauge.h"
#include "gui/widgets/FlowLayout.h"
#include "gui/StyleConstants.h"
#include "gui/RttyDecoderSensitivity.h"

#include "core/AppSettings.h"
#include "core/AudioEngine.h"
#include "core/RttyDecoder.h"
#include "core/audio/AudioTapRing.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"
#include "core/DxSpot.h"       // DxSpot — der Fund, der hinausgeht

#include "core/MoxController.h"
#include "core/RttyTx.h"
#include "core/audio/CompositeTxMicRouter.h"
#include "core/TransverterSetup.h"
#include "models/Band.h"
#include "core/RttyMakros.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QMouseEvent>
#include <QTextBlock>
#include <QTextCursor>

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>
#include <QLoggingCategory>
#include <QHBoxLayout>

#include <cmath>

Q_LOGGING_CATEGORY(lcRttyFenster, "longpath.rtty", QtInfoMsg)

namespace Longpath {

namespace {
QString baudKey()        { return QStringLiteral("RttyDecoder_BaudRate"); }
QString reverseKey()     { return QStringLiteral("RttyDecoder_ReversePolarity"); }
// Neuer Schluessel (2026-12-01): das Mass dahinter hat sich geaendert,
// ein gespeicherter alter Wert (meist 0 = alles durch) gilt nicht mehr.
QString sensitivityKey() { return QStringLiteral("RttyDecoder_Rauschsperre"); }

// Standard ham HF RTTY baud rates. 45.45 (60 wpm ITU-R teleprinter
// standard) is the universal default; the others are real, commonly-used
// alternates, not an invented list.
constexpr double kBaudRates[] = {45.45, 50.0, 56.88, 75.0, 100.0};

// Half a second of interleaved-stereo float32 at the native WDSP RX rate
// (48 kHz) -- matches AsrService's own ring sizing rationale (see
// MainWindow_Asr.cpp): reichlich for a 50ms pump timer.
constexpr int kTapRingFloats = 48000;
constexpr int kPumpIntervalMs = 50;

// Cap the visible transcript so a long, unattended RTTY session doesn't
// grow the QPlainTextEdit's document without bound.
constexpr int kMaxCharCount = 4000;

// So viele Zeichen behaelt der Puffer, aus dem die Rufzeichensuche
// liest. „CQ CQ CQ DE DL1ABC DL1ABC DL1ABC K" sind 36 Zeichen; 120
// fasst das samt Vorlauf und einem zweiten Anruf, und ein alter
// Anruf fliegt nach rund zwei Zeilen heraus statt nachzuhallen.
constexpr int kRufPufferZeichen = 120;
} // namespace

RttyDecoderApplet::RttyDecoderApplet(RadioModel* model, QWidget* parent)
    : AppletWidget(model, parent)
{
    buildUI();
    loadSettings();

    m_decoder = new RttyDecoder(this);
    connect(m_decoder, &RttyDecoder::textDecoded,
            this, &RttyDecoderApplet::onTextDecoded);
    connect(m_decoder, &RttyDecoder::statsUpdated,
            this, &RttyDecoderApplet::onStatsUpdated);
    m_decoder->setBaudRate(static_cast<float>(kBaudRates[m_baudCombo->currentIndex()]));
    m_decoder->setReversePolarity(m_reverseBtn->isChecked());
    m_decoder->start();

    // Unbind promptly when the bound slice goes away -- without this, the
    // stale sliceIndex left in AudioEngine's tap keeps routing whatever
    // slice RadioModel::addSlice() next reuses that index for (its
    // lowest-free-index reuse policy) into this decoder, silently -- not
    // a crash, but the wrong signal decodes under this applet's title.
    // This is the safety net for the slice DISAPPEARING outright; the
    // separate case of the ACTIVE slice's identity changing (a KiwiSDR
    // profile, a removed-and-replaced slice) without this one being
    // removed is MainWindow's job -- see
    // MainWindow::rebindRttyRadeAvailability(), which re-calls setSlice()
    // on every RadioModel::activeSliceChanged (bench-found 2026-09-07;
    // this applet used to be bound once, for the whole session).
    // Empfaengerwahl: liest die gemerkte Wahl, haengt sich an den
    // Empfaengerwechsel und schreibt den Zusatz ("RTTY DECODER · RX2") in
    // die Titelleiste. Die Reihenfolge zu buildUI() ist egal --
    // `initReceiverBinding()` setzt den Zusatz selbst nach.
    initReceiverBinding();
    connect(this, &AppletWidget::boundSliceChanged, this, [this](SliceModel* s) {
        setSlice(s);
    });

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
    connect(m_pumpTimer, &QTimer::timeout, this, [this]() {
        if (!m_tapRing || !m_decoder) { return; }
        // Fester Zwischenspeicher, wie beim ASR-Abholer (MainWindow_Asr.cpp):
        // ein Zeitgeber, der 20x/s laeuft, soll nicht 20x/s Speicher anfordern.
        static thread_local std::vector<float> scratch;
        const int want = kTapRingFloats / 4;  // ~125ms Stereo, reichlich Rand
        if (static_cast<int>(scratch.size()) < want) { scratch.resize(want); }
        const int got = m_tapRing->read(scratch.data(), want);
        if (got >= 2) {
            m_decoder->feedAudio(scratch.data(), got / 2);
        }
        pruefeTonEingang(got);
    });
    m_pumpTimer->start();

    // ── Und jetzt binden (2026-12-01) ────────────────────────────────
    //
    // initReceiverBinding() oben kennt die Scheibe schon, aber der Ring
    // des Abgriffs entsteht erst hier -- updateAudioTap() stieg darum
    // aus, und ein Fenster, das NACH der Scheibe entstand, bekam nie
    // Ton (tst_rtty_flex_ton, „verbindungVorDemFenster").
    if (SliceModel* s = boundSlice(); s != m_slice) {
        setSlice(s);
    } else {
        updateAudioTap();
    }
}

// ── Kommt Ton an? (2026-12-01) ───────────────────────────────────────
//
// Betreiber an der Flex: „0.7 dB · NO LOCK", beide Balken still -- und
// die Frage, ob der Dekoder ueberhaupt Ton bekommt. Das geglaettete Mass
// steht bei Rauschen und bei allem, was kein RTTY ist, ruhig um 0,7 dB;
// von „kein Ton" ist das am Bildschirm nicht zu unterscheiden. Darum
// sagt die Kapsel es selbst („NO AUDIO"), und das Protokoll meldet jeden
// Wechsel -- ohne jeden Pumpenschlag zu protokollieren.
void RttyDecoderApplet::pruefeTonEingang(int proben)
{
    if (proben >= 2) {
        m_letzterTon.start();
        if (!m_tonDa) {
            m_tonDa = true;
            qCInfo(lcRttyFenster).noquote()
                << "Ton am RTTY-Dekoder: ja (Scheibe"
                << (m_slice ? m_slice->sliceIndex() : -1) << ")";
        }
        return;
    }
    constexpr qint64 kOhneTonMs = 1500;
    if (m_tonDa && m_letzterTon.isValid() && m_letzterTon.elapsed() > kOhneTonMs) {
        m_tonDa = false;
        qCWarning(lcRttyFenster).noquote()
            << "Ton am RTTY-Dekoder: keiner seit" << kOhneTonMs << "ms (Scheibe"
            << (m_slice ? m_slice->sliceIndex() : -1) << ")";
        if (m_lockCapsule) {
            m_lockCapsule->setText(tr("NO AUDIO"));
            m_lockCapsule->setStyleSheet(QStringLiteral(
                "QLabel { background: %1; color: %2; border: 1px solid %3;"
                " border-radius: 10px; padding: 0 10px; }")
                .arg(Style::kBadgeOffBg, Style::kTextTertiary, Style::kBorder));
        }
    }
}

RttyDecoderApplet::~RttyDecoderApplet()
{
    // Stop the pump FIRST: with m_tapRing/m_decoder as a genuine C++ member
    // (unique_ptr) and a QObject child respectively, they are destroyed at
    // two DIFFERENT points during teardown (the member in this destructor's
    // own unwind, the QObject child later via ~QObject()'s automatic child
    // cleanup) -- stopping the timer explicitly here removes any question
    // of whether its queued lambda could still fire in between and touch
    // either one after it's gone.
    if (m_pumpTimer) { m_pumpTimer->stop(); }
    if (m_model && m_model->audioEngine()) {
        m_model->audioEngine()->setRttyTap(nullptr, -1);
    }
    if (m_decoder) { m_decoder->stop(); }
}

void RttyDecoderApplet::buildUI()
{
    auto* root = new QVBoxLayout(this);
    // Kein eigener Kopf: Zelle bzw. Fenster tragen ihn (auf dem Blatt
    // vom 2026-09-17 stand "RTTY DECODER" zweimal uebereinander).

    // ── Alles bricht um, nichts wird abgeschnitten (2026-12-01) ────────
    //
    // Betreiber: das RTTY-Fenster im schmalen Combined-2-Feld war
    // abgeschnitten („Send/Empf. halb weg"). Seine Regel vom selben Tag:
    // alles passt sich der Breite an. Die Zeilen sind darum FlowLayouts
    // wie beim FT8-Fenster -- wird es schmal, rutscht der Rest in die
    // naechste Zeile, statt zusammengequetscht zu werden.

    // -- Row 1: status ---------------------------------------------------
    auto* statusRow = new FlowLayout(nullptr, 6, 4);
    m_markShiftInfo = new QLabel(QStringLiteral("Mark — Hz · Shift — Hz"), this);
    m_markShiftInfo->setFont(Style::monoFont(font(), 11));
    m_markShiftInfo->setStyleSheet(QStringLiteral("color: %1;").arg(Style::kTextSecondary));
    statusRow->addWidget(m_markShiftInfo);
    statusRow->addStretch(1);

    m_snrValue = new QLabel(QStringLiteral("— dB"), this);
    m_snrValue->setFont(Style::monoFont(font(), 11));
    m_snrValue->setStyleSheet(QStringLiteral("color: %1;").arg(Style::kTextSecondary));
    statusRow->addWidget(m_snrValue);

    // Zustand als umrandete Kapsel, HAUSSTIL.md Regel 5.
    m_lockCapsule = new QLabel(tr("NO LOCK"), this);
    m_lockCapsule->setAlignment(Qt::AlignCenter);
    m_lockCapsule->setFixedHeight(20);
    // Schrift per setFont auf der Leiter (9 px versal), nicht als
    // "font-size: 10px" im Stylesheet — die drei Stellen hier waren die
    // letzten Groessen ausserhalb der Leiter (Drift-Ratsche).
    m_lockCapsule->setFont(Style::capsFont(font(), Style::kFontCaption));
    m_lockCapsule->setStyleSheet(QStringLiteral(
        "QLabel { background: %1; color: %2; border: 1px solid %3;"
        " border-radius: 10px; padding: 0 10px; }")
        .arg(Style::kBadgeOffBg, Style::kTextTertiary, Style::kBorder));
    statusRow->addWidget(m_lockCapsule);
    root->addLayout(statusRow);

    // -- Row 2: mark/space levels -----------------------------------------
    // Nebeneinander, wenn Platz ist, sonst untereinander (2026-12-01).
    auto* levelRow = new FlowLayout(nullptr, 6, 4);
    m_markLevel = new HGauge(this);
    m_markLevel->setSizePolicy(QSizePolicy::Expanding, m_markLevel->sizePolicy().verticalPolicy());
    m_markLevel->setTitle(QStringLiteral("MARK"));
    m_markLevel->setRange(0.0, 1.0);
    levelRow->addWidget(m_markLevel);
    m_spaceLevel = new HGauge(this);
    m_spaceLevel->setSizePolicy(QSizePolicy::Expanding, m_spaceLevel->sizePolicy().verticalPolicy());
    m_spaceLevel->setTitle(QStringLiteral("SPACE"));
    m_spaceLevel->setRange(0.0, 1.0);
    levelRow->addWidget(m_spaceLevel);
    root->addLayout(levelRow);

    root->addWidget(divider());

    // -- Row 3: decoded text ------------------------------------------------
    m_textOutput = new QPlainTextEdit(this);
    m_textOutput->setReadOnly(true);
    m_textOutput->setFont(Style::monoFont(font(), 12));
    m_textOutput->setMinimumHeight(90);
    m_textOutput->setStyleSheet(QStringLiteral(
        "QPlainTextEdit { background: %1; color: %2; border: 1px solid %3; }")
        .arg(Style::kInsetBg, Style::kTextPrimary, Style::kInsetBorder));
    // Ein Klick auf ein Wort im Empfangstext uebernimmt es (2026-11-30,
    // N1MM: „Left-click on a call in the RX window puts it in the
    // callsign field"). Der Klick kommt am Viewport an, nicht am Feld.
    m_textOutput->viewport()->installEventFilter(this);
    m_textOutput->viewport()->setCursor(Qt::PointingHandCursor);
    m_textOutput->setToolTip(tr(
        "Click a callsign to take it into Call, anything else into Exch."));
    root->addWidget(m_textOutput);

    // -- Row 4: controls -----------------------------------------------------
    auto* ctrlRow = new FlowLayout(nullptr, 6, 4);
    m_baudCombo = new QComboBox(this);
    for (double b : kBaudRates) {
        m_baudCombo->addItem(QStringLiteral("%1 Bd").arg(b, 0, 'f', 2), b);
    }
    connect(m_baudCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (idx < 0) { return; }
        if (m_decoder) { m_decoder->setBaudRate(static_cast<float>(kBaudRates[idx])); }
        saveSettings();
    });
    ctrlRow->addWidget(m_baudCombo);

    m_reverseBtn = blueToggle(QStringLiteral("REV"), 50);
    m_reverseBtn->setCheckable(true);
    // Englisch wie die ganze Oberflaeche (tst_oberflaeche_englisch).
    m_reverseBtn->setToolTip(tr(
        "Reverse polarity: swaps mark and space, for a station that "
        "transmits upside down. Receive only — transmitting stays standard."));
    connect(m_reverseBtn, &QPushButton::toggled, this, [this](bool) {
        // Nicht mehr direkt an den Dekoder: REV dreht die Lage um, die
        // das Seitenband vorgibt (siehe applyMarkShiftFromSlice).
        applyMarkShiftFromSlice();
        saveSettings();
    });
    ctrlRow->addWidget(m_reverseBtn);

    // Beschriftung, Regler und Wert bleiben beisammen: ein Kasten, der als
    // Ganzes umbricht, mit einer Mindestbreite, unter der der Regler nicht
    // mehr bedienbar waere.
    auto* sperrKasten = new QWidget(this);
    auto* sperrReihe = new QHBoxLayout(sperrKasten);
    sperrReihe->setContentsMargins(0, 0, 0, 0);
    sperrReihe->setSpacing(4);
    sperrReihe->addWidget(new QLabel(QStringLiteral("Empf."), sperrKasten));
    sperrKasten->setMinimumWidth(150);
    m_sensitivitySlider = new QSlider(Qt::Horizontal, this);
    m_sensitivitySlider->setRange(0, 100);
    m_sensitivityValue = insetValue(QString::number(kRttySensitivityDefault), 32);
    m_sensitivitySlider->setToolTip(tr(
        "Squelch: nothing is printed until a signal stands above the noise. "
        "0 turns it off."));
    connect(m_sensitivitySlider, &QSlider::valueChanged, this, [this](int v) {
        m_sensitivity = v;
        m_sensitivityValue->setText(QString::number(v));
        saveSettings();
    });
    sperrReihe->addLayout(sliderRow(QString(), m_sensitivitySlider, m_sensitivityValue, 0), 1);
    ctrlRow->addWidget(sperrKasten);

    m_clearBtn = styledButton(QStringLiteral("Leeren"), 60);
    connect(m_clearBtn, &QPushButton::clicked, this, [this]() {
        m_textOutput->clear();
        m_charCount = 0;
    });
    ctrlRow->addWidget(m_clearBtn);

    root->addLayout(ctrlRow);

    // ── Zeile 5: senden (2026-10-16) ─────────────────────────────────
    //
    // Der Sender (core/RttyTx.h) stand seit PR #257 fertig im Baum und
    // war von hier aus nicht erreichbar. Die Zeile ist absichtlich
    // schmal gehalten: ein Feld, zwei Knoepfe, eine Zeile Auskunft —
    // dasselbe Mass wie bei Ft8Applet, und kein Schalter, der von
    // selbst sendet.
    root->addWidget(divider());

    auto* sendRow = new FlowLayout(nullptr, 6, 4);
    m_textFeld = new QLineEdit(this);
    // Dehnt sich in seiner Zeile; Send und Stop rutschen bei schmalem
    // Fenster darunter (wie im FT8-Fenster).
    m_textFeld->setMinimumWidth(120);
    m_textFeld->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_textFeld->setPlaceholderText(tr("Text to send"));
    m_textFeld->setToolTip(tr(
        "Baudot has no lower case and no accented letters. Anything it "
        "does not know is dropped rather than altering the text."));
    connect(m_textFeld, &QLineEdit::returnPressed, this, [this]() {
        sendeText(m_textFeld->text());
    });
    sendRow->addWidget(m_textFeld);

    m_sendBtn = styledButton(tr("Send"), 64);
    connect(m_sendBtn, &QPushButton::clicked, this, [this]() {
        sendeText(m_textFeld ? m_textFeld->text() : QString());
    });
    sendRow->addWidget(m_sendBtn);

    m_stopBtn = styledButton(tr("Stop"), 48);
    m_stopBtn->setEnabled(false);
    connect(m_stopBtn, &QPushButton::clicked, this, [this]() { abbrechen(); });
    sendRow->addWidget(m_stopBtn);

    root->addLayout(sendRow);

    // ── Zeile 6: Contest -- Call, Exch, Log (2026-11-30) ─────────────
    //
    // Die Eingabezeile von N1MM in klein: wen ich arbeite und was er mir
    // gab. Daraus fuellen sich {CALL} und das Log.
    // Bricht um wie die Zeilen darueber (2026-12-01).
    auto* logRow = new FlowLayout(nullptr, 6, 4);
    m_callFeld = new QLineEdit(this);
    m_callFeld->setPlaceholderText(tr("Call"));
    m_callFeld->setFont(Style::monoFont(font(), Style::kFontSmall));
    // Feste Breite: dehnbar, aber gedeckelt liess im FlowLayout eine
    // Luecke zwischen Call und Exch (2026-12-01).
    m_callFeld->setFixedWidth(100);
    m_callFeld->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(m_callFeld, &QLineEdit::textEdited, this, [this](const QString& t) {
        // Baudot kennt keine Kleinbuchstaben, das Log auch nicht.
        const int pos = m_callFeld->cursorPosition();
        m_callFeld->setText(t.toUpper());
        m_callFeld->setCursorPosition(pos);
    });
    connect(m_callFeld, &QLineEdit::editingFinished, this, [this]() {
        const QString c = rufzeichen();
        if (!c.isEmpty()) { emit rufzeichenGewaehlt(c); }
    });
    logRow->addWidget(m_callFeld);

    m_exchFeld = new QLineEdit(this);
    m_exchFeld->setPlaceholderText(tr("Exch"));
    m_exchFeld->setFont(Style::monoFont(font(), Style::kFontSmall));
    m_exchFeld->setToolTip(tr("The exchange the other station sent."));
    m_exchFeld->setMinimumWidth(80);
    m_exchFeld->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    logRow->addWidget(m_exchFeld);

    m_logBtn = styledButton(tr("Log"), 48);
    m_logBtn->setToolTip(tr("Log this contact (Call, Exch, serial number)."));
    connect(m_logBtn, &QPushButton::clicked, this, [this]() { loggeKontakt(); });
    logRow->addWidget(m_logBtn);

    m_makroBtn = styledButton(tr("Macros…"), 72);
    m_makroBtn->setToolTip(tr("Edit the F1–F12 messages and your exchange."));
    connect(m_makroBtn, &QPushButton::clicked, this, [this]() { oeffneMakroEditor(); });
    logRow->addWidget(m_makroBtn);
    root->addLayout(logRow);

    // ── Zeile 7: F1–F12 (2026-11-30) ─────────────────────────────────
    //
    // Zwei Reihen zu sechs, wie die Tastenleiste von N1MM. Ein Klick
    // sendet wie die F-Taste selbst (MainWindowHotKeyTargets leitet
    // F1–F12 in RTTY hierher statt an den Sprachspeicher).
    m_makros = RttyMakros::laden();
    // Ein FlowLayout statt eines festen 2x6-Gitters (2026-12-01): im
    // schmalen Feld werden es eben drei oder vier Reihen, statt dass die
    // Tasten abgeschnitten werden.
    auto* makroGitter = new FlowLayout(nullptr, 4, 4);
    for (int i = 0; i < RttyMakros::kAnzahl; ++i) {
        QPushButton* b = styledButton(QString(), -1);
        b->setFont(Style::capsFont(font(), Style::kFontCaption));
        connect(b, &QPushButton::clicked, this, [this, i]() { sendeMakro(i); });
        makroGitter->addWidget(b);
        m_makroKnoepfe.append(b);
    }
    root->addLayout(makroGitter);
    beschrifteMakros();

    m_sendeStatus = new QLabel(QString(), this);
    m_sendeStatus->setStyleSheet(
        QStringLiteral("color: %1;").arg(Style::kTextSecondary));
    m_sendeStatus->setFont(Style::capsFont(font(), Style::kFontCaption));
    root->addWidget(m_sendeStatus);

    root->addStretch(1);
}

// ── Senden ───────────────────────────────────────────────────────────
//
// Die Reihenfolge ist dieselbe wie in Ft8Applet::sendeNachricht() und
// aus demselben Grund so herum: erst den Sendeweg legen, dann tasten.
// Andersherum ginge der Sender fuer einen Augenblick mit dem Mikrofon
// auf, nicht mit dem Ton.
void RttyDecoderApplet::sendeText(const QString& text, bool eigeneZeile)
{
    if (m_sendet) { return; }

    const QString sauber = text.trimmed();
    if (sauber.isEmpty()) {
        if (m_sendeStatus) { m_sendeStatus->setText(tr("nothing to send")); }
        return;
    }
    // ── Der Mikrofon-Router ist NICHT Bedingung (2026-11-30) ─────────
    //
    // Wortgleich der Befund von Ft8Applet (2026-10-28): der Router
    // gehoert zum eigenen WDSP-Sendekanal, die Flex hat keinen. Mit ihm
    // als Bedingung brach jeder RTTY-Sendeversuch an der Flex hier ab.
    // Gebraucht wird nur die Tonquelle; abgeholt wird sie beim eigenen
    // Geraet vom Router, an der Flex von der Sendepumpe
    // (MainWindow_Flex.cpp).
    if (!m_model || !m_model->rttyTxSource()) {
        if (m_sendeStatus) { m_sendeStatus->setText(tr("no transmit path")); }
        return;
    }

    // Mark und Shift kommen von der Scheibe, nicht aus einer zweiten
    // Einstellung — derselbe Grund, aus dem die Anzeige oben sie nur
    // liest: es gibt genau einen Ort, an dem sie stehen.
    const int markHz = m_slice ? m_slice->rttyMarkHz() : 2295;
    const int shiftHz = m_slice ? m_slice->rttyShiftHz() : 170;
    const float baud = m_baudCombo && m_baudCombo->currentIndex() >= 0
                           ? static_cast<float>(
                                 kBaudRates[m_baudCombo->currentIndex()])
                           : 45.45f;

    // Gesendet wird immer normgerecht (Mark = hoehere Frequenz), REV
    // gilt nur dem Empfang. Welcher Ton das ist, sagt das Seitenband.
    const SliceModel::RttyToene toene = SliceModel::rttyToene(
        m_slice ? m_slice->dspMode() : DSPMode::DIGL, markHz, shiftHz);

    RttyTxSource* quelle = m_model->rttyTxSource();
    const QString aufBand = eigeneZeile
                                ? QStringLiteral("\r\n") + sauber + QStringLiteral(" \r\n")
                                : sauber;
    if (!quelle->vorbereitenToene(aufBand, toene.markHz, toene.spaceHz, baud)) {
        if (m_sendeStatus) {
            m_sendeStatus->setText(tr("cannot send “%1”").arg(sauber));
        }
        return;
    }

    // Erst den Weg legen, dann tasten. Ohne Router (Flex) entfaellt das
    // Umlegen -- dort holt die Sendepumpe die Proben direkt.
    if (auto* router = m_model->micRouter()) {
        m_quelleVorher = static_cast<int>(router->activeSource());
        router->setActiveSource(MicSource::Rtty);
    }
    quelle->starten();

    // ── Wenn der Bandplan nein sagt, nicht weitermachen ──────────────
    //
    // Wortgleich zu Ft8Applet: setMox(true) darf abgelehnt werden
    // (falsche Betriebsart, Frequenz ausserhalb des Bandes), und die
    // Ablehnung kommt ausschliesslich als moxRejected(grund) —
    // setMox() selbst gibt nichts zurueck. Ohne diese Verbindung
    // liefe der Ton die volle Laenge des Textes weiter, waehrend
    // nichts hinausgeht.
    bool abgelehnt = false;
    if (auto* mox = m_model->moxController()) {
        QMetaObject::Connection c = connect(
            mox, &MoxController::moxRejected, this,
            [this, &abgelehnt](const QString& grund) {
                abgelehnt = true;
                if (m_sendeStatus) {
                    m_sendeStatus->setText(tr("not transmitting: %1").arg(grund));
                }
            });
        mox->setMox(true);
        disconnect(c);
    }
    if (abgelehnt) {
        const QString grund = m_sendeStatus ? m_sendeStatus->text() : QString();
        abbrechen();
        if (m_sendeStatus && !grund.isEmpty()) { m_sendeStatus->setText(grund); }
        return;
    }

    m_sendet = true;
    if (m_sendBtn)  { m_sendBtn->setEnabled(false); }
    if (m_stopBtn)  { m_stopBtn->setEnabled(true); }
    if (m_textFeld) { m_textFeld->setEnabled(false); }

    // Wie lange der Text dauert, weiss die Quelle selbst: sie hat ihn
    // schon auf Proben gelegt. Ein Zuschlag von 300 ms, damit der
    // letzte Ton draussen ist, bevor der Sender abschaltet — dieselben
    // 300 ms wie bei FT8.
    const int dauerMs = quelle->proben() > 0
                            ? (quelle->proben() * 1000) / 48000
                            : 0;
    if (m_sendeStatus) {
        m_sendeStatus->setText(tr("sending (%1 s)")
                                   .arg(dauerMs / 1000.0, 0, 'f', 1));
    }

    if (!m_sendeEndeTimer) {
        m_sendeEndeTimer = new QTimer(this);
        m_sendeEndeTimer->setSingleShot(true);
        connect(m_sendeEndeTimer, &QTimer::timeout, this,
                [this]() { sendeEnde(); });
    }
    m_sendeEndeTimer->start(dauerMs + 300);
}

void RttyDecoderApplet::sendeEnde()
{
    if (!m_sendet) { return; }
    abbrechen();
    if (m_sendeStatus) { m_sendeStatus->setText(tr("sent")); }
}

void RttyDecoderApplet::abbrechen()
{
    if (m_sendeEndeTimer) { m_sendeEndeTimer->stop(); }

    // Erst den Sender aus, dann den Weg zurueck — in dieser
    // Reihenfolge ist zu keinem Zeitpunkt das Mikrofon auf Sendung.
    if (m_model && m_model->moxController()) {
        m_model->moxController()->setMox(false);
    }
    if (m_model && m_model->rttyTxSource()) {
        m_model->rttyTxSource()->abbrechen();
    }
    if (m_model && m_model->micRouter() && m_quelleVorher >= 0) {
        m_model->micRouter()->setActiveSource(
            static_cast<MicSource>(m_quelleVorher));
    }
    m_quelleVorher = -1;
    m_sendet = false;
    if (m_sendBtn)  { m_sendBtn->setEnabled(true); }
    if (m_stopBtn)  { m_stopBtn->setEnabled(false); }
    if (m_textFeld) { m_textFeld->setEnabled(true); }
}

void RttyDecoderApplet::loadSettings()
{
    auto& st = AppSettings::instance();

    const double savedBaud = st.value(baudKey(), QStringLiteral("45.45")).toString().toDouble();
    int baudIdx = 0;
    for (size_t i = 0; i < std::size(kBaudRates); ++i) {
        if (std::abs(kBaudRates[i] - savedBaud) < 0.01) { baudIdx = static_cast<int>(i); break; }
    }
    m_baudCombo->setCurrentIndex(baudIdx);

    const bool reverse = st.value(reverseKey(), QStringLiteral("False")).toString()
                          == QStringLiteral("True");
    m_reverseBtn->setChecked(reverse);

    const int sens = st.value(sensitivityKey(),
                              QString::number(kRttySensitivityDefault)).toInt();
    m_sensitivitySlider->setValue(sens);
    m_sensitivity = sens;
    m_sensitivityValue->setText(QString::number(sens));
}

void RttyDecoderApplet::saveSettings() const
{
    auto& st = AppSettings::instance();
    st.setValue(baudKey(), QString::number(kBaudRates[m_baudCombo->currentIndex()]));
    st.setValue(reverseKey(), m_reverseBtn->isChecked() ? QStringLiteral("True")
                                                         : QStringLiteral("False"));
    st.setValue(sensitivityKey(), QString::number(m_sensitivity));
}

void RttyDecoderApplet::setSlice(SliceModel* slice)
{
    if (m_slice == slice) { return; }

    disconnect(m_markHzConn);
    disconnect(m_shiftHzConn);
    disconnect(m_modeConn);
    m_slice = slice;

    if (m_slice) {
        m_markHzConn = connect(m_slice, &SliceModel::rttyMarkHzChanged,
                               this, [this](int) { applyMarkShiftFromSlice(); });
        m_shiftHzConn = connect(m_slice, &SliceModel::rttyShiftHzChanged,
                                this, [this](int) { applyMarkShiftFromSlice(); });
        m_modeConn = connect(m_slice, &SliceModel::dspModeChanged,
                             this, [this](DSPMode) { applyMarkShiftFromSlice(); });
    }
    applyMarkShiftFromSlice();
    updateAudioTap();
}

void RttyDecoderApplet::applyMarkShiftFromSlice()
{
    if (!m_slice) {
        m_markShiftInfo->setText(QStringLiteral("Mark — Hz · Shift — Hz"));
        return;
    }
    const int mark  = m_slice->rttyMarkHz();
    const int shift = m_slice->rttyShiftHz();

    // ── Welcher Ton Mark ist, sagt das Seitenband (2026-11-30) ───────
    //
    // In DIGL ist Mark der TIEFERE Ton (siehe SliceModel::rttyToene);
    // bis heute nahm der Dekoder dort 2295 als Mark und las jedes
    // fremde Signal umgepolt. REV dreht die so bestimmte Lage noch
    // einmal um -- fuer die Gegenstation, die selbst verkehrt herum
    // sendet.
    const SliceModel::RttyToene t =
        SliceModel::rttyToene(m_slice->dspMode(), mark, shift);
    const bool rev = m_reverseBtn && m_reverseBtn->isChecked();
    const int markTon  = rev ? t.spaceHz : t.markHz;
    const int spaceTon = rev ? t.markHz : t.spaceHz;
    m_markShiftInfo->setText(QStringLiteral("Mark %1 Hz · Space %2 Hz")
                                  .arg(markTon).arg(spaceTon));
    if (m_decoder) {
        // Der Dekoder kennt Mark, Shift und „Space oben": Space liegt
        // oben, wenn der Space-Ton der hoehere ist.
        m_decoder->setMarkFreqHz(markTon);
        m_decoder->setShiftHz(shift);
        m_decoder->setReversePolarity(spaceTon > markTon);
    }
}

void RttyDecoderApplet::updateAudioTap()
{
    if (!m_model || !m_model->audioEngine() || !m_tapRing) { return; }
    if (m_slice) {
        m_model->audioEngine()->setRttyTap(m_tapRing.get(), m_slice->sliceIndex());
    } else {
        m_model->audioEngine()->setRttyTap(nullptr, -1);
    }
}

void RttyDecoderApplet::syncFromModel()
{
    // `boundSlice()` statt `activeSlice()`: steht die Empfaengerwahl auf
    // "folgt dem aktiven" (Vorgabe), ist das dasselbe wie frueher. Hat
    // jemand einen festen Empfaenger gewaehlt, bleibt der RTTY-Decoder
    // an seinem, auch waehrend woanders gearbeitet wird.
    setSlice(boundSlice());
}

bool RttyDecoderApplet::hasExtendedSettings() const
{
    return true;
}

void RttyDecoderApplet::openExtendedSettings()
{
    // Ein frisches Blatt bei jedem Oeffnen, wie bei RxApplet: Qt::Popup
    // schliesst beim Klick daneben, WA_DeleteOnClose raeumt auf.
    auto* popup = new QWidget(this, Qt::Popup);
    popup->setAttribute(Qt::WA_DeleteOnClose);
    popup->setStyleSheet(QStringLiteral(
        "QWidget { background: %1; border: 1px solid %2; }")
        .arg(Style::kPanelBg, Style::kBorder));
    auto* vbox = new QVBoxLayout(popup);
    vbox->setContentsMargins(10, 10, 10, 10);
    vbox->addWidget(receiverChoiceWidget(popup));
    popup->adjustSize();
    popup->move(mapToGlobal(QPoint(width() - popup->width(), 0)));
    popup->show();
}

QString RttyDecoderApplet::rufzeichenNachDe(const QString& strom)
{
    // Wie ein Rufzeichen: drei bis elf Zeichen, mindestens eine
    // Ziffer UND ein Buchstabe, die letzte Stelle keine Ziffer.
    // Wortgleich die Pruefung aus Ft8Applet::senderCallsign — sie
    // haelt dort „JN78", „-12", „RR73" und „73" heraus, und hier
    // zusaetzlich „599" und „5NN", die in RTTY in jedem Rapport
    // stehen.
    const auto wieRufzeichen = [](const QString& f) { return istRufzeichen(f); };

    // Ob das LETZTE Feld abgeschlossen ist, steht nicht in der Liste
    // der Felder, sondern im rohen Strom: simplified() wirft genau
    // das Trennzeichen weg, auf das es hier ankommt. „DE DL1ABC" und
    // „DE DL1ABC " sehen danach gleich aus — nur ist das erste ein
    // halb angekommenes Rufzeichen und das zweite ein fertiges.
    // Baudot schickt auch CR und LF; isSpace() deckt beides mit ab.
    const bool letztesFeldFertig =
        !strom.isEmpty() && strom.back().isSpace();

    const QStringList felder = strom.simplified().toUpper()
        .split(QLatin1Char(' '), Qt::SkipEmptyParts);

    // Von hinten: das letzte DE gilt. Ein Strom kann mehrere Anrufe
    // enthalten, und der juengste ist der, der gerade sendet.
    //
    // Wie weit hinten ein DE stehen darf, haengt am Abschluss: ist das
    // letzte Feld fertig, darf DE an zweitletzter Stelle stehen; ist
    // es noch im Wachsen, muss DE eine Stelle weiter vorn liegen,
    // sonst wird ein halbes Rufzeichen gemeldet. Genau dieser Fall
    // kostete beim ersten Anlauf einen roten Lauf: „CQ CQ DE DL1AB"
    // gab „DL1AB" zurueck.
    const int letzterDeIndex = felder.size() - (letztesFeldFertig ? 2 : 3);
    for (int i = letzterDeIndex; i >= 0; --i) {
        if (felder.at(i) != QLatin1String("DE")) { continue; }
        const QString kandidat = felder.at(i + 1);
        if (wieRufzeichen(kandidat)) { return kandidat; }
        // Ein DE mit Unsinn dahinter ist kein Treffer, aber auch kein
        // Grund, weiter nach vorn zu suchen: dann war die Stelle
        // verstuemmelt, und ein aelteres DE waere geraten.
        return {};
    }
    return {};
}

// ── Aus einem Anruf ein Fund (2026-10-17) ───────────────────────────
//
// Bis heute endete ein RTTY-Anruf im Textfeld und nirgends sonst. Der
// eigene FT8-Dekoder reicht seine Funde an RadioModel weiter
// (Spotliste, Sammler, PSK Reporter) — RTTY nicht, obwohl derselbe
// Weg offen lag. Hier ist er.
//
// Die Frequenz rechnet sich wie bei FT8: Wahlfrequenz plus Tonlage,
// bei unterem Seitenband (DIGL) minus. Die Tonlage ist bei RTTY die
// MARK-Frequenz von der Scheibe — es gibt dort genau einen Ort, an
// dem sie steht (siehe sendeText()).
void RttyDecoderApplet::meldeFundWennRufzeichen()
{
    if (!m_model) { return; }

    const QString ruf = rufzeichenNachDe(m_rufPuffer);
    if (ruf.isEmpty() || ruf == m_letzterGemeldeterRuf) { return; }
    m_letzterGemeldeterRuf = ruf;

    const double wahlHz = m_slice ? static_cast<double>(m_slice->frequency())
                                  : 0.0;
    if (wahlHz <= 0.0) { return; }
    const int markHz = m_slice ? m_slice->rttyMarkHz() : 2295;
    const bool unteresSeitenband =
        m_slice && m_slice->dspMode() == DSPMode::DIGL;

    DxSpot spot;
    spot.dxCall = ruf;
    spot.freqMhz = (wahlHz + (unteresSeitenband ? -markHz : markHz)) / 1.0e6;
    spot.snr = m_letzterSnrDb;
    // Der Modus steht im Kommentar, wie bei FT8:
    // SpotTableModel::extractMode liest ihn dort heraus. Dahinter der
    // Ausschnitt des Stroms, in dem der Anruf stand — ohne ihn ist im
    // Spot nicht zu sehen, WORAUS er gelesen wurde.
    spot.comment = QStringLiteral("RTTY  %1")
                       .arg(m_rufPuffer.simplified().right(60));
    spot.source = QStringLiteral("Longpath");
    spot.spotterCall = QStringLiteral("Longpath");
    spot.utcTime = QDateTime::currentDateTimeUtc().time();
    m_model->onNativeRttyDecode(spot);
}

void RttyDecoderApplet::onTextDecoded(const QString& text, float confidence)
{
    // ── Rauschsperre (2026-12-01) ────────────────────────────────────
    //
    // Betreiber an der Flex: Zeichensalat bei „NO LOCK". Wie MMTTY und
    // fldigi: unter der Schwelle wird nichts gezeigt. Die Haltezeit
    // steckt im Mass selbst -- der Dekoder glaettet es ueber 250 ms
    // (RttyDecoder::m_guete), ein kurzer Einbruch schneidet also nicht ab.
    //
    // Erwogen und VERWORFEN, gemessen in tst_rtty_rauschsperre: ein
    // Vorlauf (Zeichen unter der Schwelle zurueckhalten und beim Oeffnen
    // nachreichen) und ein Nachlauf von drei Zeichen. Schon bei 0 dB kommt
    // das erste Zeichen eines Durchgangs ueber die Schwelle, der Vorlauf
    // haette nur die Rauschzeichen davor nachgereicht; und der Nachlauf
    // schrieb nach jedem Durchgang drei Zeichen Salat („ZYZ").
    if (confidence < rttyConfThresholdFor(m_sensitivity)) { return; }
    zeigeText(text);
}

void RttyDecoderApplet::zeigeText(const QString& text)
{
    if (text.isEmpty()) { return; }
    auto cursor = m_textOutput->textCursor();
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(text);
    m_textOutput->setTextCursor(cursor);
    m_textOutput->ensureCursorVisible();

    m_charCount += text.size();
    if (m_charCount > kMaxCharCount) {
        // NextCharacter, not Down: RTTY text has no guaranteed line breaks
        // at all (only appears if the far station sends a Baudot CR/LF),
        // so a long unbroken run is one continuously WRAPPED paragraph --
        // "lines" moved by QTextCursor::Down are the widget's current
        // soft-wrapped visual rows (panel-width- and font-size-dependent),
        // not a fixed character count. Trimming by exact character count
        // instead removes precisely the excess regardless of wrap width.
        const int excess = m_charCount - kMaxCharCount;
        auto trimCursor = m_textOutput->textCursor();
        trimCursor.movePosition(QTextCursor::Start);
        trimCursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor, excess);
        trimCursor.removeSelectedText();
        m_charCount = m_textOutput->toPlainText().size();
    }

    // Und derselbe Text noch einmal in den kurzen Puffer, aus dem die
    // Rufzeichensuche liest. Kurz gehalten (siehe Kopfdatei): lang
    // genug fuer „... DE DL1ABC DL1ABC K", kurz genug, dass ein alter
    // Anruf nicht ewig nachhallt.
    m_rufPuffer += text;
    if (m_rufPuffer.size() > kRufPufferZeichen) {
        m_rufPuffer = m_rufPuffer.right(kRufPufferZeichen);
    }
    meldeFundWennRufzeichen();
}

void RttyDecoderApplet::onStatsUpdated(float markLevel, float spaceLevel, float snrDb, bool locked)
{
    m_markLevel->setValue(markLevel);
    m_spaceLevel->setValue(spaceLevel);

    m_snrValue->setText(QStringLiteral("%1 dB").arg(snrDb, 0, 'f', 1));
    // Fuer den Fund (siehe meldeFundWennRufzeichen): der Spot braucht
    // einen Rapport, und der steht nur hier.
    m_letzterSnrDb = static_cast<int>(std::lround(snrDb));

    if (locked) {
        m_lockCapsule->setText(QStringLiteral("LOCK"));
        m_lockCapsule->setStyleSheet(QStringLiteral(
            "QLabel { background: %1; color: %2; border: 1px solid %3;"
            " border-radius: 10px; padding: 0 10px; }")
            .arg(Style::kGreenBg, Style::kGreenText, Style::kGreenBorder));
    } else {
        m_lockCapsule->setText(tr("NO LOCK"));
        m_lockCapsule->setStyleSheet(QStringLiteral(
            "QLabel { background: %1; color: %2; border: 1px solid %3;"
            " border-radius: 10px; padding: 0 10px; }")
            .arg(Style::kBadgeOffBg, Style::kTextTertiary, Style::kBorder));
    }
}

} // namespace Longpath

namespace Longpath {

// ── Contestbetrieb (2026-11-30, Stufe 3) ─────────────────────────────

bool RttyDecoderApplet::istRufzeichen(const QString& f)
{
    // Wortgleich die Pruefung, die bis heute in rufzeichenNachDe stand:
    // drei bis elf Zeichen, mindestens eine Ziffer UND ein Buchstabe,
    // die letzte Stelle keine Ziffer. Haelt „599", „5NN", „73" heraus.
    if (f.size() < 3 || f.size() > 11) { return false; }
    bool ziffer = false;
    bool buchstabe = false;
    for (const QChar c : f) {
        if (c.isDigit()) { ziffer = true; }
        else if (c.isLetter()) { buchstabe = true; }
        else if (c != QLatin1Char('/')) { return false; }
    }
    if (!ziffer || !buchstabe) { return false; }
    if (f.back().isDigit()) { return false; }
    // Beginnt es mit einer Ziffer (Praefix wie 4X, 9A, 5N), muss nach
    // dem Praefix noch eine Ziffer kommen -- sonst ist es „5NN", der
    // Rapport, den der Kommentar in rufzeichenNachDe ausdruecklich
    // heraushalten will und den die alte Regel durchliess (2026-11-30).
    if (f.front().isDigit()) {
        bool weitereZiffer = false;
        for (int i = 1; i < f.size(); ++i) {
            if (f.at(i).isDigit()) { weitereZiffer = true; break; }
        }
        if (!weitereZiffer) { return false; }
    }
    return true;
}

QString RttyDecoderApplet::wortBei(const QString& zeile, int pos)
{
    if (pos < 0 || pos > zeile.size()) { return {}; }
    // Ein Klick genau HINTER das letzte Zeichen eines Wortes meint noch
    // dieses Wort (Qt setzt den Cursor zwischen die Zeichen).
    int a = pos;
    if (a == zeile.size() || zeile.at(a).isSpace()) {
        if (a > 0 && !zeile.at(a - 1).isSpace()) { --a; } else { return {}; }
    }
    int b = a;
    while (a > 0 && !zeile.at(a - 1).isSpace()) { --a; }
    while (b < zeile.size() && !zeile.at(b).isSpace()) { ++b; }
    QString w = zeile.mid(a, b - a);
    // Satzzeichen am Rand gehoeren nicht zum Rufzeichen („DL1ABC," „K.").
    while (!w.isEmpty() && !w.front().isLetterOrNumber()) { w.remove(0, 1); }
    while (!w.isEmpty() && !w.back().isLetterOrNumber()) { w.chop(1); }
    return w.toUpper();
}

bool RttyDecoderApplet::eventFilter(QObject* obj, QEvent* ev)
{
    if (m_textOutput && obj == m_textOutput->viewport()
        && ev->type() == QEvent::MouseButtonRelease) {
        auto* me = static_cast<QMouseEvent*>(ev);
        if (me->button() == Qt::LeftButton) {
            // Nur ein Klick, kein Ziehen: wer markiert, will kopieren.
            if (!m_textOutput->textCursor().hasSelection()) {
                klickInsEmpfangsfeld(me->position().toPoint(),
                                     me->modifiers().testFlag(Qt::ControlModifier));
            }
        }
    }
    return AppletWidget::eventFilter(obj, ev);
}

void RttyDecoderApplet::klickInsEmpfangsfeld(const QPoint& pos, bool strg)
{
    if (!m_textOutput) { return; }
    const QTextCursor c = m_textOutput->cursorForPosition(pos);
    const QString wort = wortBei(c.block().text(), c.positionInBlock());
    if (wort.isEmpty()) { return; }
    // N1MM: ein Rufzeichen geht ins Call-Feld, alles andere ins naechste
    // Exchange-Feld. Strg erzwingt das Call-Feld (auch fuer ein Wort, das
    // die Pruefung nicht als Rufzeichen erkennt, etwa „4X/OE5SOS/P").
    if (strg || istRufzeichen(wort)) {
        setzeRufzeichen(wort);
        if (m_exchFeld) { m_exchFeld->clear(); }
        emit rufzeichenGewaehlt(wort);
        return;
    }
    if (m_exchFeld) {
        const QString alt = m_exchFeld->text().trimmed();
        m_exchFeld->setText(alt.isEmpty() ? wort : alt + QLatin1Char(' ') + wort);
    }
}

QString RttyDecoderApplet::rufzeichen() const
{
    return m_callFeld ? m_callFeld->text().trimmed().toUpper() : QString();
}

void RttyDecoderApplet::setzeRufzeichen(const QString& call)
{
    if (m_callFeld) { m_callFeld->setText(call.trimmed().toUpper()); }
}

QString RttyDecoderApplet::nummerSchluessel() const
{
    const double hz = m_slice ? m_slice->frequency() : 0.0;
    return QStringLiteral("Rtty/ContestNummer/%1")
        .arg(bandKeyName(bandFromFrequency(hz)));
}

int RttyDecoderApplet::naechsteNummer() const
{
    const int n = AppSettings::instance()
                      .value(nummerSchluessel(), QStringLiteral("1")).toInt();
    return (n < 1 || n > 9999) ? 1 : n;
}

void RttyDecoderApplet::setzeMakros(const QVector<RttyMakro>& makros)
{
    m_makros = makros;
    while (m_makros.size() < RttyMakros::kAnzahl) { m_makros.append(RttyMakro{}); }
    RttyMakros::speichern(m_makros);
    beschrifteMakros();
}

void RttyDecoderApplet::beschrifteMakros()
{
    for (int i = 0; i < m_makroKnoepfe.size(); ++i) {
        QPushButton* b = m_makroKnoepfe.at(i);
        const RttyMakro m = i < m_makros.size() ? m_makros.at(i) : RttyMakro{};
        b->setText(m.name.isEmpty() ? QStringLiteral("F%1").arg(i + 1)
                                    : QStringLiteral("F%1 %2").arg(i + 1).arg(m.name));
        b->setToolTip(m.text.isEmpty() ? tr("Empty — set it under Macros…") : m.text);
        b->setEnabled(!m.text.trimmed().isEmpty());
    }
}

bool RttyDecoderApplet::sendeMakro(int index)
{
    if (index < 0 || index >= m_makros.size()) { return false; }
    const RttyMakro& m = m_makros.at(index);
    if (m.text.trimmed().isEmpty()) {
        if (m_sendeStatus) { m_sendeStatus->setText(tr("F%1 is empty").arg(index + 1)); }
        return false;
    }
    if (m_sendet) {
        // N1MM: eine zweite Taste waehrend des Sendens bricht nicht ab.
        if (m_sendeStatus) { m_sendeStatus->setText(tr("still sending")); }
        return false;
    }

    RttyMakroWerte w;
    w.meinRufzeichen = AppSettings::stationCallsign().toUpper();
    w.rufzeichen     = rufzeichen();
    w.exchange       = RttyMakros::exchange();
    w.nummer         = naechsteNummer();
    // {CALL} ohne Call haette nur den Rest gesendet -- „599 001 001"
    // ins Leere. Lieber sagen, was fehlt.
    if (w.rufzeichen.isEmpty()
        && m.text.contains(QStringLiteral("{CALL}"), Qt::CaseInsensitive)) {
        if (m_sendeStatus) { m_sendeStatus->setText(tr("no call in the Call field")); }
        return false;
    }
    if (w.meinRufzeichen.isEmpty()
        && m.text.contains(QStringLiteral("{MYCALL}"), Qt::CaseInsensitive)) {
        if (m_sendeStatus) { m_sendeStatus->setText(tr("set your callsign first")); }
        return false;
    }

    const RttyMakroErgebnis e = RttyMakros::ersetze(m.text, w);
    // Erst loggen, dann senden: {LOG} steht in N1MM hinter dem Text, aber
    // der Kontakt ist mit dem Druck auf TU fertig -- auch wenn das Senden
    // abgelehnt wird (Bandplan), soll er nicht verloren gehen.
    if (e.loggen) { loggeKontakt(); }
    if (e.text.isEmpty()) { return e.loggen; }
    // Ein Zeilenvorschub davor und danach, wie es in RTTY ueblich ist --
    // die Gegenstation sieht den Text auf eigener Zeile.
    sendeText(e.text, /*eigeneZeile=*/true);
    return m_sendet;
}

bool RttyDecoderApplet::loggeKontakt()
{
    const QString call = rufzeichen();
    if (call.isEmpty()) {
        if (m_sendeStatus) { m_sendeStatus->setText(tr("nothing to log — no call")); }
        return false;
    }
    const int nummer = naechsteNummer();
    const double hz = m_slice ? m_slice->frequency() : 0.0;

    LogEntry e;
    e.call    = call;
    e.timeOn  = QDateTime::currentDateTimeUtc();
    e.freqMHz = hz / 1.0e6;
    e.band    = bandLabel(bandFromFrequency(hz));
    // Steht ein Transverter davor, traegt der Satz die Antennenfrequenz
    // (wie Ft8Applet::logEintrag).
    TransverterSetup::logbuchFrequenz(std::llround(hz), &e.freqMHz, &e.band);
    e.mode    = QStringLiteral("RTTY");
    e.rstSent = QStringLiteral("599");
    e.rstRcvd = QStringLiteral("599");
    // ADIF: STX die gegebene Nummer, SRX_STRING was er gab.
    const QString gegeben = RttyMakros::ersetze(RttyMakros::exchange(),
                                                RttyMakroWerte{QString(), call, QString(), nummer})
                                .text;
    e.extras.append({QStringLiteral("STX_STRING"), gegeben});
    e.extras.append({QStringLiteral("STX"), QString::number(nummer)});
    const QString bekommen = m_exchFeld ? m_exchFeld->text().trimmed().toUpper() : QString();
    if (!bekommen.isEmpty()) {
        e.extras.append({QStringLiteral("SRX_STRING"), bekommen});
    }
    emit qsoFertig(e);

    // NACH dem Eintrag hochzaehlen -- der Eintrag traegt die gegebene
    // Nummer (dieselbe Lehre wie in Ft8Applet::meldeFertigesQso).
    AppSettings::instance().setValue(nummerSchluessel(), QString::number(nummer + 1));
    if (m_sendeStatus) {
        m_sendeStatus->setText(tr("logged %1 (#%2)").arg(call).arg(nummer, 3, 10, QLatin1Char('0')));
    }
    // N1MM: nach dem Loggen ist die Eingabezeile leer, fuer den naechsten.
    if (m_callFeld) { m_callFeld->clear(); }
    if (m_exchFeld) { m_exchFeld->clear(); }
    return true;
}

void RttyDecoderApplet::oeffneMakroEditor()
{
    // Nicht modal: ein exec() haengt auf macOS die Pruefstaende (siehe
    // docs/architecture/2026-10-15-pruefstaende-und-der-schirm.md), und
    // im Betrieb soll der Dekoder weiterlaufen, waehrend man schreibt.
    auto* dlg = new QDialog(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(tr("RTTY macros"));
    auto* lay = new QVBoxLayout(dlg);
    auto* grid = new QGridLayout();
    grid->addWidget(new QLabel(tr("Key"), dlg), 0, 0);
    grid->addWidget(new QLabel(tr("Label"), dlg), 0, 1);
    grid->addWidget(new QLabel(tr("Text"), dlg), 0, 2);
    QVector<QLineEdit*> namen;
    QVector<QLineEdit*> texte;
    for (int i = 0; i < RttyMakros::kAnzahl; ++i) {
        const RttyMakro m = i < m_makros.size() ? m_makros.at(i) : RttyMakro{};
        grid->addWidget(new QLabel(QStringLiteral("F%1").arg(i + 1), dlg), i + 1, 0);
        auto* n = new QLineEdit(m.name, dlg);
        n->setMaximumWidth(90);
        auto* t = new QLineEdit(m.text, dlg);
        t->setMinimumWidth(320);
        grid->addWidget(n, i + 1, 1);
        grid->addWidget(t, i + 1, 2);
        namen.append(n);
        texte.append(t);
    }
    lay->addLayout(grid);
    auto* exRow = new QHBoxLayout();
    exRow->addWidget(new QLabel(tr("My exchange"), dlg));
    auto* ex = new QLineEdit(RttyMakros::exchange(), dlg);
    ex->setToolTip(tr("# is the serial number. Example: # or 15 or JN67"));
    exRow->addWidget(ex, 1);
    lay->addLayout(exRow);
    auto* hilfe = new QLabel(tr("{MYCALL} {CALL} {EXCH} # {SENTRST} {LOG} — as in N1MM"), dlg);
    hilfe->setFont(Style::capsFont(font(), Style::kFontCaption));
    lay->addWidget(hilfe);
    auto* knoepfe = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel
                                         | QDialogButtonBox::RestoreDefaults, dlg);
    lay->addWidget(knoepfe);
    connect(knoepfe, &QDialogButtonBox::accepted, dlg, [this, dlg, namen, texte, ex]() {
        QVector<RttyMakro> neu;
        for (int i = 0; i < namen.size(); ++i) {
            neu.append({namen.at(i)->text().trimmed(), texte.at(i)->text().trimmed()});
        }
        setzeMakros(neu);
        RttyMakros::setzeExchange(ex->text().trimmed().isEmpty() ? QStringLiteral("#")
                                                                 : ex->text().trimmed());
        dlg->accept();
    });
    connect(knoepfe, &QDialogButtonBox::rejected, dlg, &QDialog::reject);
    connect(knoepfe->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, dlg,
            [namen, texte]() {
        const QVector<RttyMakro> v = RttyMakros::vorgaben();
        for (int i = 0; i < namen.size() && i < v.size(); ++i) {
            namen.at(i)->setText(v.at(i).name);
            texte.at(i)->setText(v.at(i).text);
        }
    });
    dlg->show();
}

} // namespace Longpath
