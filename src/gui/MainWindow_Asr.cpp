// SPDX-License-Identifier: GPL-3.0-or-later
//
// =================================================================
// src/gui/MainWindow_Asr.cpp  (Longpath)
// =================================================================
//
// Longpath-original.
//
// ── Die Verbindung zwischen Ton und Mitschrift ──────────────────────
//
// Der Betreiber hat am 2026-08-23 den OERTLICHEN Weg gewaehlt: ein
// Whisper-Dienst auf seinem eigenen Rechner. Der Ton verlaesst die
// Maschine nicht.
//
// Hier steht, was drei Dinge zusammenbringt: den Abgriff an der
// Tonmaschine, den Dienst, der daraus Text macht, und das Applet, das
// ihn zeigt.
//
// ── Warum das Einschalten so viel prueft ────────────────────────────
//
// Weil hier praktisch alles fehlen kann und jedes Fehlen anders
// aussieht: keine Adresse eingetragen, Dienst laeuft nicht, keine
// Scheibe zum Abhoeren. Jeder dieser Faelle muss dem Betreiber SAGEN,
// was fehlt — ein Haken, der sich stumm wieder ausschaltet, ist die
// schlechteste aller Antworten.
//
// =================================================================
// Modification history (Longpath):
//   2026-08-23 — Angelegt fuer Longpath von Martin Fischer,
//                KI-gestuetzt ueber Anthropic Claude (Cowork).
//   2026-10-21 — Eine Sonde bleibt offline: isolierte Laeufe nehmen
//                 von selbst keine Verbindung auf. Martin Fischer,
//                 KI-gestuetzt ueber Anthropic Claude.
//   2026-11-11 — uebernehmeAsrSprache(): Sprache aus dem ⚙ der
//                 Mitschrift gilt sofort. Martin Fischer,
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "gui/MainWindow.h"

#include "asr/AsrService.h"
#include "asr/RemoteAsrBackend.h"
#include "asr/WhisperServerLauncher.h"
#include "core/AppSettings.h"
#include "core/AudioEngine.h"
#include "core/LogCategories.h"
#include "core/audio/AudioTapRing.h"
#include "gui/applets/AsrApplet.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"
#include "models/SpotModel.h"

#include <QDateTime>

namespace Longpath {

namespace {
// Eine halbe Sekunde Stereo bei 48 kHz. Reichlich: der Zeitgeber des
// Dienstes leert zwanzigmal je Sekunde.
constexpr int kAsrRingFloats = 48000;
} // namespace

void MainWindow::setAsrEnabled(bool on)
{
    if (!on) {
        if (m_asrService) { m_asrService->stop(); }
        if (m_radioModel && m_radioModel->audioEngine()) {
            m_radioModel->audioEngine()->setAsrTap(nullptr, -1);
        }
        m_asrTapSlice = -1;
        return;
    }

    auto& st = AppSettings::instance();
    const QString url = st.value(QStringLiteral("AsrEndpointUrl"),
                                 QStringLiteral("http://127.0.0.1:8080/inference"))
                            .toString().trimmed();
    if (url.isEmpty()) {
        if (m_asrApplet) {
            emit m_asrApplet->enableRequested(false);
        }
        qCWarning(lcDsp) << "Spracherkennung: keine Adresse eingetragen "
                            "(AsrEndpointUrl)";
        return;
    }

    SliceModel* slice = m_radioModel ? m_radioModel->activeSlice() : nullptr;
    if (!slice) {
        const QList<SliceModel*> slices =
            m_radioModel ? m_radioModel->slices() : QList<SliceModel*>{};
        if (!slices.isEmpty()) { slice = slices.first(); }
    }
    if (!slice) {
        qCWarning(lcDsp) << "Spracherkennung: keine Scheibe zum Abhoeren";
        return;
    }

    if (!m_asrTapRing) {
        m_asrTapRing = std::make_unique<AudioTapRing>();
        m_asrTapRing->resize(kAsrRingFloats);
    }
    m_asrTapRing->reset();

    if (!m_asrService) {
        m_asrService = new AsrService(this);
        if (m_asrApplet) { m_asrApplet->setService(m_asrService); }
    }

    // ── Den Dienst selbst starten (2026-09-17) ───────────────────────
    //
    // Betreiber: "ein Startknopf fuer den Dienst aus Longpath heraus,
    // damit du das Terminal nicht brauchst" — "ja bitte". Zeigt die
    // Adresse auf diesen Rechner und ist der Automatikstart nicht
    // abgeschaltet, wird whisper-server als Kindprozess gestartet, wenn
    // er nicht schon laeuft. Ob er antwortet, sagt danach das Backend;
    // scheitert der Start (kein Programm, kein Modell), steht der Grund
    // im Applet.
    const bool autoStart = st.value(QStringLiteral("AsrAutoStartServer"),
                                    QStringLiteral("True")).toString()
                               .compare(QStringLiteral("True"), Qt::CaseInsensitive) == 0;
    // Eine Sonde bleibt offline (2026-10-21): hier startet sonst ein
    // eigener Whisper-Server als Prozess, samt Port. Siehe
    // AppSettings::darfVonSelbstVerbinden().
    if (autoStart && AppSettings::darfVonSelbstVerbinden()
        && WhisperServerLauncher::endpointIsLocal(url)) {
        auto& launcher = WhisperServerLauncher::instance();
        if (launcher.state() != WhisperServerLauncher::State::Running
            && launcher.state() != WhisperServerLauncher::State::Starting) {
            launcher.start(WhisperServerLauncher::configFromSettings());
        }
    }

    RemoteAsrConfig cfg;
    cfg.url = url;
    cfg.apiKey = st.value(QStringLiteral("AsrApiKey"), QString()).toString();
    cfg.language = st.value(QStringLiteral("AsrLanguage"),
                            QStringLiteral("de")).toString();
    cfg.model = st.value(QStringLiteral("AsrModel"),
                         QStringLiteral("whisper-1")).toString();
    m_asrService->setBackend(std::make_unique<RemoteAsrBackend>(cfg));
    m_asrService->setSource(m_asrTapRing.get(), 48000);

    // Der Abgriff ZULETZT: erst wenn der Dienst steht, darf der
    // Tonfaden schreiben. Umgekehrt liefe der Ring voll, bevor jemand
    // ihn leert, und der erste Sprechabschnitt waere zerhackt.
    m_asrService->start();
    if (!m_asrService->isRunning()) { return; }

    m_asrTapSlice = slice->sliceIndex();
    if (m_radioModel->audioEngine()) {
        m_radioModel->audioEngine()->setAsrTap(m_asrTapRing.get(),
                                               m_asrTapSlice);
    }
    qCInfo(lcDsp).nospace()
        << "Spracherkennung an: " << url << ", Scheibe " << m_asrTapSlice
        << ", Sprache " << cfg.language;
}

void MainWindow::uebernehmeAsrSprache()
{
    // Die Sprache steckt im Erkenner, der beim Einschalten gebaut wird
    // (RemoteAsrConfig). Statt ihn im Lauf umzubauen — der Arbeiter
    // haelt einen nackten Zeiger darauf, siehe AsrService::setBackend —
    // einmal aus und wieder an. Kostet einen halben Durchgang, und nur
    // dann, wenn der Betreiber die Sprache wechselt.
    if (!m_asrService || !m_asrService->isRunning()) { return; }
    setAsrEnabled(false);
    setAsrEnabled(true);
}

// ── Der CQ-Rufer aus der Mitschrift als Spot (2026-12-02) ────────────
//
// Die Regel selbst steht in asr/RufzeichenLeser (nach SparkGap): gemeldet
// wird nur, wer CQ ruft, und erst nach zwei sauberen Lesungen (drei fuer
// ein Rufzeichen ausserhalb der MASTER.SCP). Hier wird daraus ein Spot
// auf der gehoerten Frequenz, Quelle "Voice" — er steht im Panadapter
// und in der Spot-Liste wie jeder andere, und geht nirgends hinaus.
void MainWindow::meldeMitschriftSpot(const QString& call, double khz)
{
    SpotModel* spots = m_radioModel ? m_radioModel->spotModel() : nullptr;
    if (!spots || call.isEmpty() || khz <= 0.0) { return; }

    constexpr int kLebensdauerSek = 600;   // = POOL_S: so lange zaehlt eine Lesung
    const double mhz = khz / 1000.0;
    const QString quelle = QStringLiteral("Voice");
    QMap<QString, QString> kvs;
    kvs[QStringLiteral("callsign")] = call;
    kvs[QStringLiteral("rx_freq")] = QString::number(mhz, 'f', 6);
    kvs[QStringLiteral("tx_freq")] = QString::number(mhz, 'f', 6);
    kvs[QStringLiteral("mode")] = QStringLiteral("SSB");
    kvs[QStringLiteral("source")] = quelle;
    kvs[QStringLiteral("spotter_callsign")] = quelle;
    kvs[QStringLiteral("comment")] = tr("CQ · read from the transcript");
    kvs[QStringLiteral("timestamp")] = QString::number(QDateTime::currentSecsSinceEpoch());
    kvs[QStringLiteral("lifetime_seconds")] = QString::number(kLebensdauerSek);
    spots->applySpotStatus(spots->dedupIndexFor(call, mhz), kvs);
    qCInfo(lcDsp).nospace() << "Mitschrift: CQ-Rufer " << call << " auf " << khz
                            << " kHz gemeldet";
}

} // namespace Longpath
