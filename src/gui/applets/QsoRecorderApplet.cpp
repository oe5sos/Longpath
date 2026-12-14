// Ported from Thetis sources:
//   Project Files/Source/Console/clsAudioRecordPlayback.cs, original licence
//   from Thetis source is included below
//
// Thetis v2.10.3.15 (@852bf0e). Diese Datei ist Longpath/Longpath-original
// und uebernimmt KEINEN C#-Code; sie leitet Verhalten und Feldauswahl aus
// der oben genannten Quelle ab. Der Kopf steht hier trotzdem vollstaendig,
// weil die Herkunftstabelle sie fuehrt und weil eine Nennung mehr niemandem
// schadet — eine fehlende dagegen schon.

/*  clsAudioRecordPlayback.cs

This file is part of a program that implements a Software-Defined Radio.

This code/file can be found on GitHub : https://github.com/ramdor/Thetis

Copyright (C) 2020-2026 Richard Samphire MW0LGE

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.

The author can be reached by email at

mw0lge@grange-lane.co.uk
*/
//
//============================================================================================//
// Dual-Licensing Statement (Applies Only to Author's Contributions, Richard Samphire MW0LGE) //
// ------------------------------------------------------------------------------------------ //
// For any code originally written by Richard Samphire MW0LGE, or for any modifications       //
// made by him, the copyright holder for those portions (Richard Samphire) reserves the       //
// right to use, license, and distribute such code under different terms, including           //
// closed-source and proprietary licences, in addition to the GNU General Public License      //
// granted above. Nothing in this statement restricts any rights granted to recipients under  //
// the GNU GPL. Code contributed by others (not Richard Samphire) remains licensed under      //
// its original terms and is not affected by this dual-licensing statement in any way.        //
// Richard Samphire can be reached by email at :  mw0lge@grange-lane.co.uk                    //
//============================================================================================//

// no-port-check: Zitiert Thetis clsAudioRecordPlayback.cs an vier Stellen als Quelle fuer
// Verhalten (Beschreibung einlesen, Platzpruefung, Loeschen, Nachhoeren);
// die Oberflaeche ist Longpath-original. Siehe THETIS-PROVENANCE.md.
// =================================================================
// src/gui/applets/QsoRecorderApplet.cpp  (Longpath)
// =================================================================
//
// Longpath-original. Begruendung steht im Header.
//
// =================================================================
// Modification history (Longpath):
//   2026-08-19 — Original fuer NereusSDR von Martin Fischer,
//                 KI-gestuetzt ueber Anthropic Claude (Cowork).
// =================================================================

#include "QsoRecorderApplet.h"
#include "gui/Zahlentext.h"
#include "core/AppSettings.h"
#include "gui/ScopedChildWidget.h"

#include "gui/StyleConstants.h"
#include "gui/styles/PopupMenuStyle.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#include <QDir>
#include <QAction>
#include <QUrl>
#include <QDesktopServices>
#include <QMenu>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

namespace Longpath {

namespace {

// mm:ss — Sekunden allein sind ab einer Minute nicht mehr lesbar.
// Punktgroesse nur anfassen, wenn es eine gibt. Kopflos laeuft Qt mit
// Pixelgroessen, dort ist pointSizeF() == -1, und -1 minus eins ist eine
// Warnung je Beschriftung — im Test hundertfach, im Betrieb still.
void nudgePointSize(QFont& f, double delta)
{
    if (f.pointSizeF() > 0.0) { f.setPointSizeF(f.pointSizeF() + delta); }
}

QString clockText(double seconds)
{
    const int total = static_cast<int>(seconds);
    return QStringLiteral("%1:%2")
        .arg(total / 60, 2, 10, QLatin1Char('0'))
        .arg(total % 60, 2, 10, QLatin1Char('0'));
}

} // namespace

QsoRecorderApplet::QsoRecorderApplet(RadioModel* model, QWidget* parent)
    : AppletWidget(model, parent)
{
    buildUI();

    if (m_model) {
        connect(&m_model->qsoRecorder(),
                &QsoRecorderController::recordingChanged,
                this, [this](bool) { refreshState(); });
        connect(&m_model->qsoRecorder(),
                &QsoRecorderController::secondsChanged,
                this, [this](double) { refreshState(); });
        connect(&m_model->qsoRecorder(),
                &QsoRecorderController::samplesLost,
                this, [this]() {
            // Eine Luecke in einer Aufnahme faellt sonst erst auf, wenn
            // man sie braucht.
            if (m_lossLabel) {
                m_lossLabel->setText(QStringLiteral(
                    "⚠ samples were lost — the recording has a gap"));
                m_lossLabel->setVisible(true);
            }
        });
        connect(&m_model->qsoRecorder(),
                &QsoRecorderController::diskSpaceLow,
                this, [this]() {
            // Die Aufnahme bis hierhin ist vollstaendig auf der Platte
            // — nur zu Ende ist sie frueher, als jemand gewollt haette.
            if (m_lossLabel) {
                m_lossLabel->setText(QStringLiteral(
                    "⚠ recording stopped — disk space is low"));
                m_lossLabel->setVisible(true);
            }
            refreshState();
            refreshList();
        });
    }

    refreshState();
    refreshList();

    // Frequenz, Betriebsart und Verbindung aendern sich ohne den Recorder.
    // Gleicher Text loest bei QLabel kein neues Layout aus.
    auto* headTimer = new QTimer(this);
    connect(headTimer, &QTimer::timeout, this, [this]() { refreshHead(); });
    headTimer->start(1000);
}

QString QsoRecorderApplet::recordingFolder() const
{
    // Neben die Einstellungen, wie beim Sprachspeicher — ein Ort, den
    // man wiederfindet, ohne zu suchen.
    const QString base = AppSettings::dataDir();
    QDir().mkpath(base + QStringLiteral("/recordings"));
    return base + QStringLiteral("/recordings");
}

void QsoRecorderApplet::buildUI()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* body = new QWidget(this);
    auto* vbox = new QVBoxLayout(body);
    vbox->setContentsMargins(6, 4, 6, 6);
    vbox->setSpacing(5);

    // ── Kopfzeile: Knopf, Uhr mit Ziel, was mitgeschrieben wird ──────
    {
        auto* row = new QHBoxLayout;
        row->setSpacing(6);

        m_recBtn = styledButton(QStringLiteral("● Record"), 82);
        m_recBtn->setToolTip(QStringLiteral(
            "Record this QSO: what you hear on the left channel, your own "
            "voice on the right. Nothing is transmitted — both taps only "
            "listen in."));
        connect(m_recBtn, &QPushButton::clicked,
                this, &QsoRecorderApplet::onRecordClicked);
        row->addWidget(m_recBtn);

        m_clock = new QLabel(QStringLiteral("00:00"), body);
        QFont f = m_clock->font();
        f.setStyleHint(QFont::Monospace);
        nudgePointSize(f, 2.0);
        f.setBold(true);
        m_clock->setFont(f);
        m_clock->setStyleSheet(QStringLiteral("QLabel { color: %1; }")
                                   .arg(QLatin1String(Style::kTextPrimary)));
        row->addWidget(m_clock);

        row->addStretch(1);

        // Dieselben Angaben, die in die Beschreibungsdatei wandern.
        m_headInfo = new QLabel(body);
        QFont hf = m_headInfo->font();
        hf.setStyleHint(QFont::Monospace);
        nudgePointSize(hf, -1.0);
        m_headInfo->setFont(hf);
        m_headInfo->setStyleSheet(QStringLiteral(
            "QLabel { color: %1; }")
            .arg(QLatin1String(Style::kTextScale)));
        row->addWidget(m_headInfo);

        vbox->addLayout(row);
    }

    // ── Zwei Spuren, gleich gross ────────────────────────────────────
    //
    // Der ganze Grund fuer die Aufteilung: eine gemeinsame Anzeige
    // laesst Stille nicht von „Mikrofon aus" unterscheiden.
    {
        auto* row = new QHBoxLayout;
        row->setSpacing(6);

        auto makeTrack = [&](const QString& title, const char* colour,
                             QLabel** peakOut, QWidget** barOut,
                             QWidget** fillOut) {
            auto* box = new QWidget(body);
            box->setStyleSheet(QStringLiteral(
                "QWidget { background: %1; border: 1px solid %2;"
                " border-radius: 6px; }")
                .arg(QLatin1String(Style::kInsetBg),
                     QLatin1String(Style::kBorderSubtle)));
            auto* col = new QVBoxLayout(box);
            col->setContentsMargins(6, 4, 6, 6);
            col->setSpacing(4);

            auto* head = new QHBoxLayout;
            auto* name = new QLabel(title, box);
            name->setStyleSheet(QStringLiteral(
                "QLabel { color: %1; font-size: 11px; border: none; }")
                .arg(QLatin1String(Style::kTextSecondary)));
            head->addWidget(name);
            head->addStretch(1);

            auto* peak = new QLabel(QStringLiteral("—"), box);
            QFont pf = peak->font();
            pf.setStyleHint(QFont::Monospace);
            nudgePointSize(pf, -1.0);
            peak->setFont(pf);
            peak->setStyleSheet(QStringLiteral(
                "QLabel { color: %1; border: none; }")
                .arg(QLatin1String(colour)));
            head->addWidget(peak);
            col->addLayout(head);

            auto* bar = new QWidget(box);
            bar->setFixedHeight(7);
            bar->setStyleSheet(QStringLiteral(
                "QWidget { background: %1; border: none; border-radius: 2px; }")
                .arg(QLatin1String(Style::kAppBg)));
            auto* barLay = new QHBoxLayout(bar);
            barLay->setContentsMargins(0, 0, 0, 0);
            barLay->setSpacing(0);
            auto* fill = new QWidget(bar);
            fill->setStyleSheet(QStringLiteral(
                "QWidget { background: %1; border: none; border-radius: 2px; }")
                .arg(QLatin1String(colour)));
            fill->setFixedWidth(0);
            barLay->addWidget(fill);
            barLay->addStretch(1);
            col->addWidget(bar);

            *peakOut = peak;
            *barOut  = bar;
            *fillOut = fill;
            return box;
        };

        row->addWidget(makeTrack(QStringLiteral("OTHER STATION"),
                                 Style::kAccent,
                                 &m_rxPeak, &m_rxBar, &m_rxFill), 1);
        row->addWidget(makeTrack(QStringLiteral("YOUR VOICE"),
                                 Style::kAmberWarn,
                                 &m_txPeak, &m_txBar, &m_txFill), 1);
        vbox->addLayout(row);
    }

    m_lossLabel = new QLabel(body);
    m_lossLabel->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; font-size: 11px; }")
        .arg(QLatin1String(Style::kAmberText)));
    m_lossLabel->setVisible(false);
    vbox->addWidget(m_lossLabel);

    // ── Was schon aufgenommen wurde ──────────────────────────────────
    //
    // Die Antwort auf „wo ist die Aufnahme von vorhin". Kein zweites
    // Fenster dafuer.
    m_list = new QListWidget(body);
    m_list->setMaximumHeight(96);
    m_list->setStyleSheet(QStringLiteral(
        "QListWidget { background: %1; border: 1px solid %2;"
        " border-radius: 6px; color: %3; font-size: 11px; }"
        "QListWidget::item { padding: 1px 4px; }"
        "QListWidget::item:selected { background: %4; color: %5; }")
        .arg(QLatin1String(Style::kInsetBg),
             QLatin1String(Style::kBorderSubtle),
             QLatin1String(Style::kTextSecondary),
             QLatin1String(Style::kBlueBg),
             QLatin1String(Style::kBlueText)));
    // Loeschen aus der Liste. Aus der Thetis-Durchsicht
    // (DeleteRecording, clsAudioRecordPlayback.cs:776
    // [@852bf0e]) — dort raeumt sie auch den Ordner mit
    // weg, wenn er leer bleibt; das lassen wir, unser Ordner ist fest.
    //
    // Mit Rueckfrage: eine geloeschte Aufnahme kommt nicht wieder, und
    // die Beschreibung geht mit.
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_list, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
        QListWidgetItem* item = m_list->itemAt(pos);
        if (!item) { return; }
        const QString file = item->data(Qt::UserRole).toString();
        if (file.isEmpty()) { return; }

        ScopedChildWidget<QMenu> menuOwner(window());   // stirbt nicht mit dem Rahmen, siehe ScopedChildWidget.h
        const QPointer<QsoRecorderApplet> self(this);   // Menue am Fenster: ein nativer Vorfahr gab ihm keinen Fensterbezug (2026-09-30)
        QMenu& menu = *menuOwner.get();
        menu.setStyleSheet(QString::fromLatin1(kPopupMenu));
        QAction* listen = menu.addAction(
            m_player.isPlaying() && m_player.currentPath() == file
                ? QStringLiteral("Stop playback")
                : QStringLiteral("Listen (double-click)"));
        QAction* reveal = menu.addAction(QStringLiteral("Show in folder"));
        menu.addSeparator();
        QAction* del = menu.addAction(QStringLiteral("Delete recording"));

        const QAction* chosen = menu.exec(m_list->mapToGlobal(pos));
        // Das Elternteil kann waehrend exec() gestorben sein — dann ist
        // auch das Menue weg und `this` eine Leiche. Siehe ScopedChildWidget.h.
        if (!menuOwner || !self) { return; }
        if (chosen == listen) {
            if (m_player.isPlaying() && m_player.currentPath() == file) {
                m_player.stop();
            } else {
                QString err;
                if (!m_player.play(file, &err) && m_lossLabel) {
                    m_lossLabel->setText(
                        QStringLiteral("cannot play: %1").arg(err));
                    m_lossLabel->setVisible(true);
                }
            }
        } else if (chosen == reveal) {
            QDesktopServices::openUrl(
                QUrl::fromLocalFile(recordingFolder()));
        } else if (chosen == del) {
            if (QMessageBox::question(this, QStringLiteral("QSO Recorder"),
                    QStringLiteral("Delete this recording and its "
                                   "description? This cannot be undone."))
                != QMessageBox::Yes) {
                return;
            }
            // Erst anhalten, dann loeschen: eine Datei, die gerade
            // gespielt wird, unter dem Abspieler wegzuziehen ist der
            // kuerzeste Weg zu einem Absturz.
            if (m_player.currentPath() == file) { m_player.stop(); }
            QFile::remove(file);
            QString side = file;
            if (side.endsWith(QStringLiteral(".wav"), Qt::CaseInsensitive)) {
                side.chop(4);
                QFile::remove(side + QStringLiteral(".json"));
            }
            refreshList();
        }
    });

    // Doppelklick zum Nachhoeren. Nachhoeren gehoert zum Aufnehmen —
    // aus der Thetis-Durchsicht (PlayFileViaPCAudio,
    // clsAudioRecordPlayback.cs:1862 [@852bf0e]). Der Ton
    // geht an das Standard-Ausgabegeraet, nicht in den Sender.
    connect(m_list, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem* item) {
        if (!item) { return; }
        const QString file = item->data(Qt::UserRole).toString();
        if (file.isEmpty()) { return; }

        if (m_player.isPlaying() && m_player.currentPath() == file) {
            m_player.stop();
            return;
        }
        QString err;
        if (!m_player.play(file, &err) && m_lossLabel) {
            m_lossLabel->setText(QStringLiteral("cannot play: %1").arg(err));
            m_lossLabel->setVisible(true);
        }
    });

    m_list->setToolTip(QStringLiteral(
        "Recordings on disk. Double-click to listen through the speakers "
        "— nothing is transmitted. Left channel is the other station, "
        "right channel is your own voice; any audio editor can split "
        "them."));
    vbox->addWidget(m_list);

    vbox->addStretch();
    root->addWidget(body);
}

void QsoRecorderApplet::onRecordClicked()
{
    if (!m_model) { return; }
    QsoRecorderController& rec = m_model->qsoRecorder();

    if (rec.isRecording()) {
        // Die Aufnahme ist schon auf der Platte (streamend seit
        // 2026-09-02, siehe QsoRecorder.h) — stop() schliesst die
        // Datei nur noch und schreibt die Beschreibung daneben. Kam
        // nichts an, hat QsoRecorder::stop() die leere Datei schon
        // selbst wieder entfernt.
        const bool gotAudio = rec.recorder().rxFrames() > 0
                            || rec.recorder().txFrames() > 0;
        rec.stop();

        // Eine leere Aufnahme ist kein Fehler, sondern ein Versehen —
        // jemand hat zweimal geklickt. Ein modaler Kasten dafuer ist
        // zu viel; die Zeile darunter sagt es und geht wieder weg.
        if (!gotAudio && m_lossLabel) {
            m_lossLabel->setText(QStringLiteral(
                "nothing was recorded — no audio arrived"));
            m_lossLabel->setVisible(true);
        }
        refreshList();
    } else {
        // ── Passt das ueberhaupt noch? ───────────────────────────
        //
        // Aus der Thetis-Durchsicht vom 2026-08-19 (erneuert
        // 2026-09-02): Thetis prueft mit OkToRecord() vor dem Start
        // und noch einmal WAEHREND der Aufnahme auf einem Zeitgeber,
        // und stoppt sich selbst, wenn der Platz knapp wird
        // (clsAudioRecordPlayback.cs:630-692 [@852bf0e]). Seit die
        // Aufnahme selbst streamend auf die Platte geht (statt im
        // Arbeitsspeicher zu sammeln) und zeitlich unbegrenzt laeuft,
        // gilt dieselbe Pruefung wie bei Thetis auch hier — die
        // laufende Wache ist QsoRecorderController::checkDiskSpace().
        if (!QsoRecorderController::hasEnoughDiskSpace(recordingFolder())) {
            warnWithoutBlocking(QStringLiteral(
                    "Not enough free disk space to start recording "
                    "(less than %1% free).")
                    .arg(QsoRecorderController::freeSpacePercentFloor()));
            return;
        }

        if (m_lossLabel) { m_lossLabel->setVisible(false); }

        QsoRecordingInfo info;
        info.utcStart = QDateTime::currentDateTimeUtc();

        // Was gespeichert wird, kommt aus dem Modell — und steht
        // gleichzeitig im Kopf. Was man sieht, ist was in der
        // Beschreibungsdatei landet.
        // Die aktive Scheibe, nicht die erste: aufgenommen wird, was
        // man gerade hoert.
        SliceModel* s = m_model->activeSlice();
        if (!s) { s = m_model->sliceById(0); }
        if (s) {
            // datenZahl, NICHT anzeigeZahl: das landet in der
            // Beschreibungsdatei neben der Aufnahme, die andere
            // Programme lesen. Ein Komma waere dort ein Fehler.
            info.frequency = datenZahl(s->frequency() / 1.0e6, 6);
            info.mode      = SliceModel::modeName(s->dspMode());
        }
        rec.setSliceId(s ? s->sliceIndex() : 0);

        // Der Dateiname steht schon fest, bevor die Aufnahme beginnt —
        // anders als vorher, wo er erst beim Speichern am Ende
        // gebraucht wurde: QsoRecorder oeffnet die Datei jetzt sofort.
        const QString stamp = info.utcStart
                                  .toString(QStringLiteral("yyyyMMdd-HHmmss"));
        const QString call = info.callsign;
        const QString name = call.isEmpty()
            ? QStringLiteral("qso-%1.wav").arg(stamp)
            : QStringLiteral("qso-%1-%2.wav").arg(stamp, call);
        const QString path = recordingFolder() + QLatin1Char('/') + name;

        QString err;
        if (!rec.start(path, info, &err)) {
            warnWithoutBlocking(
                QStringLiteral("Could not start recording: %1").arg(err));
            return;
        }
    }
    refreshState();
}

// A warning that does not stop the event loop. QMessageBox::warning()
// runs a nested loop until the box is dismissed; behind the Record button
// that turned every automated press into a hang (CI, 2026-09-18) and would
// do the same to the automation bridge. open() shows the same box, window-
// modal, and returns.
void QsoRecorderApplet::warnWithoutBlocking(const QString& text)
{
    auto* box = new QMessageBox(QMessageBox::Warning,
                                QStringLiteral("QSO Recorder"), text,
                                QMessageBox::Ok, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    // Nicht nativ, sonst wird aus open() auf macOS ein blockierendes
    // [NSAlert runModal] (Qt 6.11, 2026-09-24).
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    box->setOption(QMessageBox::Option::DontUseNativeDialog);
#endif
    box->open();
}

void QsoRecorderApplet::refreshState()
{
    if (!m_model) { return; }
    const QsoRecorderController& rec = m_model->qsoRecorder();
    const bool on = rec.isRecording();

    if (m_recBtn) {
        m_recBtn->setText(on ? QStringLiteral("■ Stop")
                             : QStringLiteral("● Record"));
        // Rot NUR beim Aufnehmen. Ein dauerhaft roter Knopf ist keine
        // Auskunft, sondern Farbe.
        m_recBtn->setStyleSheet(on
            ? QStringLiteral(
                "QPushButton { background: %1; border: 1px solid %2;"
                " border-radius: 6px; color: %3; font-size: 11px;"
                " padding: 3px 8px; }")
                .arg(QLatin1String(Style::kRedBg),
                     QLatin1String(Style::kRedBorder),
                     QLatin1String(Style::kRedText))
            : QString());
    }

    if (m_clock) { m_clock->setText(clockText(rec.recorder().recordedSeconds())); }

    refreshHead();

    // Die Balken. Breite in Anteilen der Spurbreite, damit sie mit dem
    // Fenster mitgehen.
    auto setFill = [](QWidget* bar, QWidget* fill, float peak) {
        if (!bar || !fill) { return; }
        const int w = qMax(0, bar->width());
        fill->setFixedWidth(static_cast<int>(w * qBound(0.0f, peak, 1.0f)));
    };
    setFill(m_rxBar, m_rxFill, on ? rec.lastRxPeak() : 0.0f);
    setFill(m_txBar, m_txFill, on ? rec.lastTxPeak() : 0.0f);

    auto setPeakText = [on](QLabel* l, float peak) {
        if (!l) { return; }
        if (!on || peak <= 0.0f) { l->setText(QStringLiteral("—")); return; }
        const double db = 20.0 * std::log10(static_cast<double>(peak));
        l->setText(QStringLiteral("%1 dB").arg(anzeigeZahl(db, 0)));
    };
    setPeakText(m_rxPeak, rec.lastRxPeak());
    setPeakText(m_txPeak, rec.lastTxPeak());
}

// Waehrend der Aufnahme: was in ihre Beschreibungsdatei geht. Sonst: was
// ein Druck auf Record jetzt aufnaehme. „no radio" nur ohne Verbindung —
// bis 2026-12-14 stand es da, sobald noch nichts aufgenommen war.
void QsoRecorderApplet::refreshHead()
{
    if (!m_model || !m_headInfo) { return; }
    const QsoRecorderController& rec = m_model->qsoRecorder();
    QString text = QStringLiteral("no radio");

    if (rec.isRecording() && !rec.recorder().info().frequency.isEmpty()) {
        const QsoRecordingInfo& i = rec.recorder().info();
        text = QStringLiteral("%1 · %2").arg(i.frequency, i.mode);
    } else if (m_model->istIrgendwieVerbunden()) {
        SliceModel* s = m_model->activeSlice();
        if (!s) { s = m_model->sliceById(0); }
        text = s ? QStringLiteral("%1 · %2").arg(
                       datenZahl(s->frequency() / 1.0e6, 6),
                       SliceModel::modeName(s->dspMode()))
                 : QString();
    }
    m_headInfo->setText(text);
}

void QsoRecorderApplet::refreshList()
{
    if (!m_list) { return; }
    m_list->clear();

    QDir dir(recordingFolder());
    const auto files = dir.entryInfoList(QStringList{QStringLiteral("*.wav")},
                                         QDir::Files, QDir::Time);
    for (const QFileInfo& f : files) {
        // Die Beschreibung neben der Datei, wenn es sie gibt. Ein
        // Dateiname ist in einem halben Jahr keine Auskunft; „DL1ABC ·
        // 14.205.000 · LSB · 6:41" ist eine.
        //
        // Aus der Thetis-Durchsicht (GetJSONDetailsFromFile,
        // clsAudioRecordPlayback.cs:1102 [@852bf0e]).
        const QsoRecordingInfo info = readQsoDescription(f.absoluteFilePath());

        QStringList parts;
        parts << (info.utcStart.isValid()
                      ? info.utcStart.toLocalTime()
                            .toString(QStringLiteral("dd.MM. HH:mm"))
                      : f.lastModified().toString(
                            QStringLiteral("dd.MM. HH:mm")));

        if (!info.callsign.isEmpty())  { parts << info.callsign; }
        if (!info.frequency.isEmpty()) { parts << info.frequency; }
        if (!info.mode.isEmpty())      { parts << info.mode; }
        if (info.seconds > 0.0)        { parts << clockText(info.seconds); }

        // Ohne Beschreibung bleibt der Dateiname — besser als eine
        // Zeile, die nur ein Datum traegt.
        if (parts.size() == 1) { parts << f.completeBaseName(); }

        auto* item = new QListWidgetItem(parts.join(QStringLiteral("  ·  ")));
        item->setData(Qt::UserRole, f.absoluteFilePath());
        item->setToolTip(f.absoluteFilePath());
        m_list->addItem(item);
    }
    if (files.isEmpty()) {
        m_list->addItem(QStringLiteral("no recordings yet"));
    }
}

void QsoRecorderApplet::syncFromModel()
{
    refreshState();
}

} // namespace Longpath
