// no-port-check: AetherSDR-derived Longpath file.  Transport lifecycle
// (start/stop/onNewConnection/onClientDisconnected) is adapted from
// AetherSDR src/core/TciServer.{h,cpp} [@0cd4559]; Longpath diverges in
// bind address, double-start contract, signal set, and client table type.
// Registered in docs/attribution/aethersdr-reconciliation.md.

// src/core/TciServer.cpp  (Longpath)
// Longpath-original — TCI WebSocket server implementation.
//
// Transport pattern ported from AetherSDR src/core/TciServer.{h,cpp} [@0cd4559].
// Per-client field set condensed from Thetis TCIServer.cs:684-790 [v2.10.3.13].
//
// Modification history (Longpath):
//   2026-05-10 — Phase 3J-1 Task 2.1 by J.J. Boyd (KG4VCF);
//                AI-assisted transformation via Anthropic Claude Code.
//   2026-09-17 — MOX release on client loss: m_moxOwner is set on
//                trx:N,true, cleared on trx:N,false / moxStateChanged(false),
//                and onClientDisconnected() unkeys the radio if the owner
//                vanished while MOX was on; a keyed-client watchdog pings
//                the owner every second and releases MOX after three
//                unanswered pings (hung client, socket still open).
//                NereusSDR-original; see TciServer.h.

#ifdef HAVE_WEBSOCKETS

#include "TciServer.h"
#include "SettingsBackup.h"
#include "QsoConfirmation.h"
#include "core/ZeroBeatService.h"
#include "core/AudioChain.h"
#include "core/TxAudioCheck.h"
#include "core/TransverterSetup.h"
#include "TciClientSession.h"
#include "TciProtocol.h"
#include "TciSendQueue.h"
#include "core/LogbookDatei.h"
#include <QFileInfo>
#include "core/LogbuchRueckschau.h"
#include "core/LogbuchAendern.h"
#include "core/SotaNachtrag.h"
#include "core/SotaGipfel.h"
#include "core/AdifLog.h"
#include "core/LogbookStats.h"
#include "core/LogbuchBilder.h"
#include "core/LogbuchGesamtbilder.h"
#include "core/Maidenhead.h"
#include "core/DxccFlag.h"
#include <QFile>
#include <QSet>
#include <QRegularExpression>
#include "core/SpotAuswahl.h"
#include <QColor>
#include "core/RotorPeilung.h"
#include "core/RufPeilung.h"
#include "core/DxccColorProvider.h"
#include "core/TciFeld.h"
#include "core/LocatorJagd.h"   // Ft8Gehoert
#include "core/WsprDecoder.h"   // WsprSpot
#include "core/DxClusterClient.h"
#include "core/WsjtxClient.h"
#include "core/SupportBundle.h"
#include "gui/applets/Ft8PlatzStand.h"
#include <QBuffer>
#include <QDir>
#include <QImage>
#include "core/SpotCollectorClient.h"
#include "core/PotaClient.h"
#include "core/SotaClient.h"
#include "core/FreeDVReporterClient.h"
#include "core/PskReporterClient.h"
#include "core/RotorController.h"
#include "models/SpotModel.h"
#include "models/LogEntry.h"
#include "TciBinaryFrame.h"
#include "TciSensorManager.h"
#include "LogCategories.h"
#include "models/RadioModel.h"
#include "models/MemoryList.h"    // memory_list: (2026-11-30)
#include "models/MemoryRecord.h"
#include "models/SpotTableModel.h"  // spot_liste: (2026-12-08)
#include "models/SliceModel.h"  // Phase 3J-1 closeout: SliceModel signal wireup for local broadcast.
#include "models/bandstack/BandStackController.h"
#include "core/Bakenmonitor.h"
#include "core/Bakenplan.h"
#include "models/NotchModel.h"  // TNF section 6.4: master notch enable broadcast.
#include "core/MicProfileManager.h"
#include "core/dsp/RxLeveler.h"
#include "core/PureSignal.h"
#include "core/safety/SwrProtectionController.h"
#include "core/StepAttenuatorController.h"
#include "core/BoardCapabilities.h"
#include "core/strip/StripChain.h"
#include "core/strip/AudioPlugin.h"
#include "core/strip/StripSettings.h"
#include "models/TransmitModel.h"  // Phase 3J-1 closeout (review P2): MON / TUN broadcast wireup.
#include "MoxController.h"         // Phase 3J-1 closeout (review P2): MOX broadcast wireup.
#include "TxSliceArbiter.h"        // Codex review round 6: tx_frequency follows the TX-bound slice.
#include "AudioEngine.h"           // Phase 3J-1 closeout (review P1 #1): volume change broadcast.
#include "TciVolume.h"             // tciLinearToDbVolume / tciAudioGainToDb for volume frames.
#include "WdspEngine.h"
#include "wdsp_api.h"   // Phase 3J-1 closeout Item 15 (2026-05-12) — GetTXAMeter direct call
#include "RxChannel.h"
#include "TxChannel.h"
#include "AppSettings.h"  // Phase 18: TciIqSwap + TciAlwaysStreamIq flags
#include "CredentialStore.h"        // Fernzugriffs-Token (Schluesselbund)

// Phase 16 Task 16.3 (sub-commit b): WDSP RESAMPLEF lifecycle.
// resample.h declares create_resampleF / destroy_resampleF / xresampleF, and
// the RESAMPLEF typedef.  The void*-opaque FV wrappers (create_resampleFV /
// xresampleFV / destroy_resampleFV) live in resample.c:342-360 [WDSP TAPR v1.29]
// but are NOT declared in resample.h — they are forward-declared here.
//
// create_resampleFV(in_rate, out_rate) calls create_resampleF(1, 0, 0, 0, in_rate,
// out_rate), so size=0 + null buffers are safe at construction time; xresampleFV
// sets in/out/size per-call.  Verified by reading resample.c:342-360.
extern "C" {
#include "resample.h"
// FV wrappers are not declared in resample.h — forward-declare them:
void* create_resampleFV(int in_rate, int out_rate);
void  xresampleFV(float* input, float* output, int numsamps, int* outsamps, void* ptr);
void  destroy_resampleFV(void* ptr);
}

#include <QElapsedTimer>
#include <QHostAddress>
#include <QTimer>
#include <QWebSocket>
#include <QNetworkInterface>
#include <QHostInfo>
#include <QUrl>
#include <array>
#include <QWebSocketCorsAuthenticator>  // Herkunftsprüfung, siehe start()
#include <QWebSocketServer>
#include <QDateTime>
#include <cmath>
#include <QRandomGenerator>          // Token aus der Systemquelle

#include <algorithm>  // std::clamp — drive:/tune_drive:-Broadcasts

namespace Longpath {

// ── rueckstauFrei() (2026-10-01) ─────────────────────────────────────────────
//
// Darf an diesen Socket noch ein Binaerrahmen? Qt puffert, was der Client
// nicht abholt, und der Puffer waechst ohne Grenze.
//
// Das trifft genau den Fall, fuer den die Handfunke gebaut ist: ein Telefon,
// das iOS einfriert, wenn es in die Tasche wandert. Die Verbindung bleibt
// formal offen, der Client holt aber nichts mehr ab — und der Server
// schaufelt bei 12 kHz mu-law gut 13 kB in jede Sekunde hinein. Nach einer
// Viertelstunde in der Tasche waeren das zwölf Megabyte je Strom.
//
// Ab der Schwelle wird verworfen statt gepuffert. Das ist die richtige Wahl
// fuer Ton und Bild: beide sind nur im Augenblick etwas wert. Was der Client
// verpasst hat, will er beim Zurueckkommen nicht nachgereicht bekommen — er
// will das JETZT hoeren und sehen, nicht die Viertelstunde von vorhin.
//
// 256 kB sind bei 13 kB/s rund zwanzig Sekunden Rueckstand. Wer so weit
// hinterherhaengt, hat kein Puffer-, sondern ein Leitungsproblem.
// Gehoert diese Herkunft zu DIESEM Rechner?
//
// Vergleicht nur den Hostnamen der Herkunft (Schema und Port sind egal —
// die Weboberflaeche kann auf jedem Port liegen) gegen:
//   * localhost / 127.0.0.1 / ::1
//   * jede IP-Adresse einer laufenden Netzwerkkarte
//   * den eigenen Rechnernamen, mit und ohne ".local" (Bonjour)
//
// Absichtlich NICHT per Namensaufloesung geprueft: ein DNS-Server, auf den
// Longpath keinen Einfluss hat, duerfte sonst entscheiden, wer an das
// Funkgeraet darf.
static bool istEigeneHerkunft(const QString& origin)
{
    const QUrl url(origin);
    const QString host = url.host().trimmed().toLower();
    if (host.isEmpty()) { return false; }

    if (host == QLatin1String("localhost")
        || host == QLatin1String("127.0.0.1")
        || host == QLatin1String("::1")) {
        return true;
    }

    // Eigene Adressen
    const auto alle = QNetworkInterface::allInterfaces();
    for (const auto& iface : alle) {
        if (!iface.flags().testFlag(QNetworkInterface::IsRunning)) { continue; }
        for (const auto& entry : iface.addressEntries()) {
            if (entry.ip().toString().compare(host, Qt::CaseInsensitive) == 0) {
                return true;
            }
        }
    }

    // Eigener Rechnername, mit und ohne .local
    const QString eigen = QHostInfo::localHostName().trimmed().toLower();
    if (!eigen.isEmpty()) {
        const QString kurz = eigen.section(QLatin1Char('.'), 0, 0);
        if (host == eigen || host == kurz
            || host == kurz + QLatin1String(".local")) {
            return true;
        }
    }
    return false;
}

static bool rueckstauFrei(QWebSocket* ws)
{
    static constexpr qint64 kMaxAusstehend = 256 * 1024;
    return ws && ws->bytesToWrite() < kMaxAusstehend;
}


// ── Constructor / destructor ─────────────────────────────────────────────────
//
// Phase 2 Task 2.1: constructor body is intentionally empty — no meter timers,
// no TX-chrono timer, no status-received wiring.  Those arrive in later phases:
//   - Phase 9:  meter broadcast timer (broadcastStatus at 200 ms)
//   - Phase 17: TX_CHRONO timer for WSJT-X
// AetherSDR src/core/TciServer.cpp:53-152 [@0cd4559] shows what the full
// constructor looks like; we port only what Phase 2 needs.

TciServer::TciServer(RadioModel* model, QObject* parent)
    : QObject(parent)
    , m_model(model)
    // From design doc §1 — TciServer owns one TciProtocol; it is the shared
    // dispatch engine across all clients (single-instance, transport-blind).
    , m_protocol(std::make_unique<TciProtocol>(model, this))
{
    // Phase 3J-1 closeout Item 12 (2026-05-12): seed per-slice RX gain atomics
    // to 1.0 (0 dB).  TciApplet pushes the persisted slice-A gain via
    // setSliceRxGainLinear on construction; this default is the fallback
    // before that hookup runs.
    // Zero beat fuer die App (2026-12-13): das Ergebnis an alle, gleich
    // von welchem Ausloeser -- auch Taste und Menue am Mac.
    if (model != nullptr && model->zeroBeat() != nullptr) {
        connect(model->zeroBeat(), &ZeroBeatService::finished, this,
                [this](int, bool found, int delta) {
            const QString z = QStringLiteral("zero_beat_ok:%1,%2,%3;")
                                  .arg(m_zeroBeatTrx).arg(found ? 1 : 0).arg(delta);
            for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
                if (!it.value()->authenticated) { continue; }
                it.value()->sendQueue.push(TciSendQueue::Priority::Control, z);
            }
        });
    }
    for (int rx = 0; rx < kMaxTciRxSlices; ++rx) {
        m_sliceRxGainLinear[rx].store(1.0f, std::memory_order_release);
        m_sliceRxPeakAbs[rx].store(0.0f, std::memory_order_release);
    }

    // ── Phase 3J-1 bench fix (2026-05-11): seed TCI compat-flag defaults ────
    //
    // WSJT-X / JTDX / Hamlib's TCI driver gate TCI-audio mode on the server
    // identifier — they enable TCI audio ONLY when the server advertises as
    // ExpertSDR3 protocol + SunSDR2PRO device.  An unknown identifier
    // (Thetis / Longpath) makes WSJT-X fall back to non-TCI audio: the
    // radio keys via the trx command but WSJT-X never streams TX_AUDIO_STREAM
    // binary frames, and sends `trx:0,true;` (no `,tci` suffix) because it
    // never entered TCI-audio mode.
    //
    // These compat flags exist as Setup → CAT/Network/TCI checkboxes for
    // users who explicitly want the Thetis/NereusSDR identifier (some Thetis-
    // native loggers prefer it).  But the SAFE default for the most-common
    // client (WSJT-X) is ON.  Seed defaults to "True" on first launch if the
    // keys are absent — this ensures the settings persist to disk (so the
    // user's UI toggle has something concrete to flip) AND that an
    // unconfigured install works with WSJT-X out of the box.
    //
    // Idempotent: only seeds when key is absent; explicit user "False"
    // setting (toggled off in UI) is respected.
    {
        auto& s = AppSettings::instance();
        bool seeded = false;
        if (!s.contains(QStringLiteral("TciEmulateExpertSDR3Protocol"))) {
            s.setValue(QStringLiteral("TciEmulateExpertSDR3Protocol"), QStringLiteral("True"));
            seeded = true;
        }
        if (!s.contains(QStringLiteral("TciEmulateSunSDR2Pro"))) {
            s.setValue(QStringLiteral("TciEmulateSunSDR2Pro"), QStringLiteral("True"));
            seeded = true;
        }
        if (seeded) {
            qCInfo(lcTci) << "TciServer: seeded TCI compat-flag defaults "
                             "(ExpertSDR3 + SunSDR2PRO emulation) — required for "
                             "WSJT-X TCI-audio mode";
        }
    }

    m_pingTimer = new QTimer(this);  // parented — destroyed with server

    // From Thetis TCIServer.cs:6001-6003 [v2.10.3.13] — PingFrameTimer callback
    // fires sendPingFrame("Thetis") for each connected client.
    // Per Thetis TCIServer.cs:2650-2654 inline comment: ping frames are every 20s
    // per RFC 6455; we don't expect a Pong back within any timeout — we use the
    // ping itself to surface a dead socket via Qt's automatic write-error path.
    connect(m_pingTimer, &QTimer::timeout, this, [this]() {
        for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
            // From Thetis TCIServer.cs:2784 [v2.10.3.13] — sendPingFrame enqueue.
            // Qt6's QWebSocket::ping handles RFC 6455 frame construction and
            // socket-state-based error suppression internally.
            it.key()->ping(QByteArrayLiteral("Thetis"));
        }
    });

    // Phase 14: shared outbound drain timer.
    // Each tick drains each client's TciSendQueue in priority order, capped
    // at kDrainMaxPerTick frames per client to avoid starving the event loop
    // when one client is flooded.
    //
    // Interval 5ms: Thetis uses a sender thread blocked on
    // m_outboundFrameEvent.WaitOne(20) (TCIServer.cs:1770 [v2.10.3.13]),
    // which wakes immediately on enqueue or after 20ms.  A 5ms timer drains
    // promptly without the per-thread overhead and stays well within TCI's
    // 20ms latency budget.
    m_drainTimer = new QTimer(this);
    m_drainTimer->setInterval(5);   // 5ms drain tick; see rationale above
    connect(m_drainTimer, &QTimer::timeout, this, [this]() {
        // Phase 15: collapse coalesced VFO updates into pending notifications
        // BEFORE per-client drain so the just-drained frames participate in
        // this tick. From Thetis TCIServer.cs:1722-1727 [v2.10.3.13].
        m_protocol->drainCoalescedNotifications();

        // Code review, 2026-09-13: ws->sendTextMessage()/sendBinaryMessage()
        // below can synchronously drive a socket to UnconnectedState on a
        // broken pipe / peer reset, which emits QWebSocket::disconnected()
        // same-thread (no queued connection anywhere in this class) and
        // reenters onClientDisconnected() -> m_clients.erase() on the very
        // entry a loop below may be parked on -- invalidating that loop's
        // iterator and dangling a `session` reference bound into the erased
        // hash node. stop() already guards the analogous hazard around its
        // own close() calls (see its comment); the three loops below did
        // not. A snapshot copy is the minimal fix: QHash's value type here
        // is std::shared_ptr<TciClientSession>, so copying the hash is a
        // cheap key-pointer + refcount-bump copy, and iterating the copy
        // is unaffected by whatever onClientDisconnected() does to the
        // real m_clients meanwhile -- each snapshot entry keeps its own
        // session alive regardless.
        const QHash<QWebSocket*, std::shared_ptr<TciClientSession>> clientsSnapshot = m_clients;

        // Broadcast any drained notifications to all clients.
        // Without this, drainCoalescedNotifications() populates
        // m_pendingNotifications but nothing pumps it to the send queues.
        while (m_protocol->hasPendingNotification()) {
            const QString notif = m_protocol->takePendingNotification();
            for (auto sit = clientsSnapshot.cbegin(); sit != clientsSnapshot.cend(); ++sit) {
                // Das Anmeldetor hielt bis 2026-09-30 nur EINGEHENDE Befehle
                // auf. Ausgehend lief alles weiter: Frequenz, Betriebsart,
                // Sendezustand gingen auch an eine Verbindung aus dem Netz,
                // die sich nie angemeldet hat. Wer den Port findet, konnte
                // mitlesen, was die Station gerade macht, ohne das Token zu
                // kennen — und `trx:`-Meldungen verraten sogar, wann gesendet
                // wird. Ein Tor, das nur in eine Richtung schliesst, ist keins.
                if (!sit.value()->authenticated) { continue; }
                sit.value()->sendQueue.push(TciSendQueue::Priority::Control, notif);
            }
        }

        // Phase 14 per-client send-queue drain (unchanged):
        constexpr int kDrainMaxPerTick = 64;
        for (auto it = clientsSnapshot.begin(); it != clientsSnapshot.end(); ++it) {
            QWebSocket* ws    = it.key();
            const auto& session = it.value();
            QString frame;
            int drained = 0;
            while (drained < kDrainMaxPerTick && session->sendQueue.tryPop(&frame)) {
                ws->sendTextMessage(frame);
                // Phase 3J-1 closeout Item 2 (2026-05-12): firehose for
                // TciLogWindow.  Strip the trailing ';' for the log view.
                {
                    QString logLine = frame;
                    if (logLine.endsWith(QLatin1Char(';'))) {
                        logLine.chop(1);
                    }
                    emit messageLogged(QStringLiteral("out"), session->peer,
                                       logLine,
                                       QDateTime::currentMSecsSinceEpoch());
                }
                ++drained;
            }
            // Sync the legacy framesDropped field for Phase 22 ClientChainApplet.
            session->framesDropped = session->sendQueue.dropCount();
        }

        // Phase 16 Task 16.3 (sub-commit c): RX audio drain.
        // For each client that has audio subscriptions, read from the per-slice
        // AudioRingSpsc, optionally resample, encode as a TCI binary frame, and
        // send directly via sendBinaryMessage.
        //
        // From Thetis TCIServer.cs:5444-5512 [v2.10.3.13] — the sendRXAudioStream
        // loop reads samples, resamples, encodes, and calls sendBinaryFrame.
        // Longpath replicates this per drain-tick rather than in a dedicated thread.
        // ── Verteilen, bevor gelesen wird (2026-09-30) ──────────────────────
        //
        // Der Erzeugerring m_audioRing[rx] hat EINEN Verbraucher: diese
        // Schleife. Frueher popte jeder Client direkt daraus — wer zuerst
        // kam, nahm die Abtastwerte, der zweite bekam Stille mit Loechern.
        // Ein Ring, viele Leser, das geht nicht auf.
        //
        // Jetzt wird der Ring genau einmal geleert und sein Inhalt an alle
        // Sitzungen weitergereicht, die diesen Empfaenger abonniert haben.
        // Danach liest jede aus IHREM Vorrat — mit ihrer Blockgroesse, ihrer
        // Rate, ihrem Format. Hat niemand abonniert, wird trotzdem geleert,
        // damit der Ring nicht volllaeuft und der DSP-Faden ins Verwerfen
        // gerät.
        {
            static thread_local std::vector<uint8_t> verteiler;
            // Ein Stereo-Rahmen sind zwei floats, also acht Byte. NUR ganze
            // Rahmen weiterreichen: bricht man mitten in einem Paar ab, ist
            // ab dem naechsten Block links und rechts vertauscht und die
            // Wertgrenzen verschoben — im Pruefstand kam daraufhin -4,2e14
            // heraus, weil vier Bytes aus zwei verschiedenen floats als einer
            // gelesen wurden.
            static constexpr int kRahmenBytes = 2 * int(sizeof(float));
            // Portionsweise, hoechstens eine halbe Sitzungskapazitaet je
            // Runde. tryPushCopy verwirft naemlich die GANZE Eingabe, wenn
            // sie nicht in den freien Platz passt (bewusst so — ein
            // Teilschreiben wuerde die Rahmenausrichtung zerstoeren, siehe
            // AudioRingSpsc.h). Ein Schwung, der groesser ist als der
            // Sitzungsring, kaeme also nirgends an: im Pruefstand wurden 250
            // ms auf einmal eingespeist, und der Vorrat blieb leer, waehrend
            // der Abfluss altes Scratch als Ton verschickte (-4,2e14).
            //
            // Im Betrieb kommt das nie vor — der Abfluss laeuft alle 5 ms,
            // das sind 960 Byte. Die Schranke greift nur, wenn sich etwas
            // angestaut hat, und laesst den Stau dann ueber mehrere Takte
            // abfliessen statt ihn zu verwerfen.
            static constexpr size_t kPortion = 32768;
            for (int rx = 0; rx < kMaxTciRxSlices; ++rx) {
                size_t da = std::min(m_audioRing[rx].usedBytes(), kPortion);
                da -= da % kRahmenBytes;
                if (da == 0) { continue; }
                if (verteiler.size() < da) { verteiler.resize(da); }
                const qint64 gelesen =
                    m_audioRing[rx].popInto(verteiler.data(), static_cast<int>(da));
                if (gelesen <= 0) { continue; }
                for (auto cit = clientsSnapshot.cbegin();
                     cit != clientsSnapshot.cend(); ++cit) {
                    const auto& s = cit.value();
                    if (!s->audioStreamEnabled.contains(rx)) { continue; }
                    // tryPushCopy verwirft bei Überlauf das Neueste. Ein
                    // Client, der nicht abholt (eingefrorenes Telefon), staut
                    // damit niemanden auf — er verliert nur seinen eigenen
                    // Ton, und das hoert man beim Zurueckkommen als Sprung,
                    // nicht als wachsende Verzoegerung.
                    s->audioVorrat[rx].tryPushCopy(verteiler.data(),
                                                   static_cast<int>(gelesen));
                }
            }
        }

        for (auto cit = clientsSnapshot.begin(); cit != clientsSnapshot.end(); ++cit) {
            QWebSocket* ws = cit.key();
            const auto& session  = cit.value();

            for (int rx : session->audioStreamEnabled) {
                if (rx < 0 || rx >= kMaxTciRxSlices) { continue; }

                // Der Ring traegt IMMER 48 kHz stereo verschraenkt — das legt
                // onAudioFrameReady() fest, das L und R paarweise hineinlegt,
                // ohne die Wunschkanalzahl des Clients zu kennen. Die
                // Kanalzahl unten ist das SENDEFORMAT, nicht das Ringformat.
                static constexpr int kRingChannels = 2;

                const int channels = session->audioStreamChannels;  // 1 oder 2
                const int perChSamples = session->audioStreamSamples;  // Vorgabe 2048

                // Ein Block ist perChSamples ZEITPUNKTE lang, unabhaengig
                // davon, wie viele Kanaele der Client haben will.
                //
                // From Thetis TCIServer.cs:5896-5911 [v2.10.3.15] — Thetis
                // haelt getrennte L/R-Warteschlangen, baut bei channels <= 1
                // ein Feld der Laenge packetSamples nur aus links, sonst
                // packetSamples * 2 verschraenkt, und ruft danach in BEIDEN
                // Faellen leftPending.Advance(packetSamples) und
                // rightPending.Advance(packetSamples). Die Blockdauer haengt
                // dort also nicht an der Kanalzahl.
                //
                // Bis 2026-09-30 rechnete Longpath hier totalSamples =
                // perChSamples * channels und popte das aus dem Stereoring.
                // Bei channels == 1 waren das nur perChSamples/2 Zeitpunkte,
                // und L,R,L,R lief als vermeintliches Mono weiter. Am echten
                // Geraet (ANVELINA, 20 m) gemessen: 24 064 Werte/s statt
                // 12 000 bei ausgehandelten 12 kHz — genau Faktor zwei, dazu
                // vermischte Kanaele und eine Oktave zu tiefer Ton.
                const int ringSamples = perChSamples * kRingChannels;
                const int wantBytes = ringSamples * static_cast<int>(sizeof(float));

                if (session->audioVorrat[rx].usedBytes() < static_cast<size_t>(wantBytes)) {
                    continue;  // noch nicht genug beisammen; naechster Takt
                }

                // Pop from the ring into the scratch buffer.
                // Scratch is sized for kMaxDrainSamples = 2048*2 floats.
                const int maxScratch = kMaxDrainSamples;
                if (ringSamples > maxScratch) { continue; }  // safety

                const qint64 got = session->audioVorrat[rx].popInto(
                    reinterpret_cast<uint8_t*>(m_drainScratch.data()),
                    wantBytes);
                if (got < wantBytes) { continue; }

                // Phase 3J-1 closeout Item 12 (2026-05-12): apply per-slice
                // TCI RX gain BEFORE resample (so the gain stays in the 48k
                // domain and the resampler sees clean amplitude).  Item 13:
                // track block peak |sample| for TciApplet's slice level meter
                // -- replaces the fake sine-wave placeholder.
                const float sliceGainRoh =
                    m_sliceRxGainLinear[rx].load(std::memory_order_acquire);

                // ── Den lokalen AF-Regler herausrechnen (2026-09-30) ────────
                //
                // Der TCI-Abgriff sitzt HINTER WDSPs panel.gain1 (rxa.c:698),
                // und Longpath speist dort den AF-Regler ein
                // (RxChannel::setAfGain). Wer am Rechner leise stellt, weil
                // er dort gerade nicht zuhört, macht damit auch das Telefon
                // leise — und am Telefon lässt sich nichts dagegen tun: der
                // TCI-Pegelregler kann ausdrücklich nur dämpfen.
                //
                // In Thetis passiert das NICHT. Dort ist PanelGain1 ein
                // eigener Per-RX-Regler (radio.cs:1079-1090, gespeist von
                // ptbRX0Gain), auf den die Hauptlautstärke nicht wirkt
                // (audio.cs:248-258 -> cmaster.cs:954-957); der TCI-Abgriff
                // liegt davor. Longpath hat beide Regler zu einem
                // verschmolzen und legt die Dämpfung damit in den Fernton
                // hinein, den Thetis herausshält. Das ist eine
                // Portierungslücke, kein Entwurf.
                //
                // Longpath kennt das Problem bereits und hat es für den
                // VAX-Abgriff genauso gelöst — AudioEngine.cpp:1370-1387,
                // dort steht es wörtlich: VAX erbe sonst "whatever
                // attenuation the speaker slider is currently applying,
                // which is wrong". Dieselbe Rechnung, dieselbe Begründung,
                // derselbe Schutz gegen Division durch fast Null.
                //
                // Bei ganz zugedrehtem Regler bleibt es still: die Werte sind
                // innerhalb von WDSP schon mit ~0 multipliziert worden, da
                // ist nichts mehr zurückzuholen. Das behebt erst ein Abgriff
                // vor panel.gain1.
                float afInverse = 1.0f;
                if (!m_model.isNull() && m_model->wdspEngine()) {
                    if (RxChannel* ch = m_model->wdspEngine()->rxChannel(rx)) {
                        const double af = ch->afGain();
                        if (af > 0.001) { afInverse = static_cast<float>(1.0 / af); }
                    }
                }
                const float sliceGain = sliceGainRoh * afInverse;

                float blockPeak = 0.0f;
                if (sliceGain != 1.0f) {
                    for (int i = 0; i < ringSamples; ++i) {
                        m_drainScratch[i] *= sliceGain;
                        const float a = std::fabs(m_drainScratch[i]);
                        if (a > blockPeak) { blockPeak = a; }
                    }
                } else {
                    // No gain adjust -- just track peak without mutating samples.
                    for (int i = 0; i < ringSamples; ++i) {
                        const float a = std::fabs(m_drainScratch[i]);
                        if (a > blockPeak) { blockPeak = a; }
                    }
                }
                m_sliceRxPeakAbs[rx].store(blockPeak, std::memory_order_release);

                // Resample if the client requested a rate other than 48000 Hz.
                // Phase 16: xresampleFV resamples in-place using the per-session
                // per-slice RESAMPLEF instance created in handleAudioSubscribe.
                const float* samples = m_drainScratch.data();
                int outSamples = ringSamples;

                // Nur wenn Ringformat und Sendeformat sich decken, darf der
                // Block unveraendert weiter: 48 kHz und stereo. Alles andere
                // muss durch die kanalweise Behandlung darunter — auch reines
                // Mono bei 48 kHz, das frueher hier durchrutschte und den
                // verschraenkten Stereoblock als Mono ausgab.
                const bool ringFormatPasst =
                    (session->audioSampleRate == 48000) && (channels == kRingChannels);

                if (!ringFormatPasst) {
                    // KANALWEISE umtasten. Bis 2026-09-30 lief der verschränkte
                    // Stereopuffer als EIN Strom durch einen einzigen
                    // Resampler — WDSPs RESAMPLEF rechnet aber einkanalig und
                    // reell (resample.c: ein Ringpuffer, kein Kanalbegriff).
                    // Folge: L und R vermischten sich, UND die Tonhöhe stimmte
                    // nicht, weil der Resampler die doppelte Abtastzahl sah
                    // und faktisch von 96 kHz herunterrechnete. Betraf jede
                    // Rate ausser 48000; nur dort wird hier ganz übersprungen.
                    // Belegt an WDSP selbst in
                    // tests/tst_tci_audio_resample_channels.cpp.
                    static constexpr int kMaxOutSamples = kMaxDrainSamples * 8;
                    static thread_local std::array<float, kMaxOutSamples> outBuf{};
                    static thread_local std::array<float, kMaxDrainSamples> chIn{};
                    static thread_local std::array<float, kMaxOutSamples> chOut{};

                    const bool umtasten = (session->audioSampleRate != 48000);

                    bool ok = true;
                    int framesOut = 0;
                    for (int ch = 0; ch < channels && ok; ++ch) {
                        // Welchen Ringkanal dieser Ausgabekanal traegt. Bei
                        // Mono ist das der LINKE — nicht die Mischung aus
                        // beiden. From Thetis TCIServer.cs:5897-5900
                        // [v2.10.3.15]: `leftPending.CopyTo(interleaved, 0,
                        // packetSamples)` im Zweig `channels <= 1`.
                        const int quelle = std::min(ch, kRingChannels - 1);

                        // Auftrennen: nur diesen Kanal, dicht gepackt. Der
                        // Schritt ist kRingChannels, weil der RING stereo ist
                        // — nicht `channels`, das Sendeformat.
                        for (int i = 0; i < perChSamples; ++i) {
                            chIn[i] = m_drainScratch[i * kRingChannels + quelle];
                        }

                        int n = 0;
                        if (umtasten) {
                            auto rIt = session->audioResamplers.find(
                                TciClientSession::resamplerKey(rx, ch));
                            if (rIt == session->audioResamplers.end()) { ok = false; break; }
                            xresampleFV(chIn.data(), chOut.data(), perChSamples, &n,
                                        rIt.value());
                        } else {
                            // 48 kHz Mono: nur entschraenken, nichts umtasten.
                            std::copy(chIn.begin(), chIn.begin() + perChSamples,
                                      chOut.begin());
                            n = perChSamples;
                        }
                        if (ch == 0) {
                            framesOut = n;
                        } else if (n != framesOut) {
                            // Beide Resampler laufen mit denselben Raten und
                            // derselben Blocklänge; verschiedene Längen wären
                            // ein Fehler in WDSP. Dann lieber diesen Block
                            // auslassen als versetzte Kanäle senden.
                            ok = false;
                            break;
                        }
                        if (framesOut * channels > kMaxOutSamples) { ok = false; break; }

                        // Wieder verschränken.
                        for (int i = 0; i < framesOut; ++i) {
                            outBuf[i * channels + ch] = chOut[i];
                        }
                    }
                    if (!ok) { continue; }
                    outSamples = framesOut * channels;
                    samples    = outBuf.data();
                }

                // Encode + send binary frame.
                // From Thetis TCIServer.cs:5510 [v2.10.3.13]:
                //   sendBinaryFrame(buildStreamPayload(receiver, sampleRate,
                //       sampleType, interleaved.Length, RX_AUDIO_STREAM,
                //       channels, encoded));
                const QByteArray frame = TciBinaryFrame::buildStreamPayload(
                    rx,
                    session->audioSampleRate,
                    session->audioSampleType,
                    outSamples,         // flat count (length field in header)
                    static_cast<int>(TciStreamType::RxAudioStream),
                    channels,
                    samples);

                // Nur senden, wenn der Client hinterherkommt. Begruendung
                // an rueckstauFrei(): ein eingefrorenes Telefon haelt die
                // Verbindung offen und holt nichts ab.
                if (rueckstauFrei(ws)) {
                    ws->sendBinaryMessage(frame);
                } else {
                    session->framesDropped += 1;
                }
            }
        }
    });

    // Phase 19: RX sensor broadcast timer.
    //
    // From Thetis TCIServer.cs:2554-2566 [v2.10.3.13] — setRxSensorsEnabled
    // creates a System.Threading.Timer(RxSensorsTimerCallback, null, 0, intervalMs)
    // when enabled is true.
    //
    // Longpath equivalent: a QTimer on the main thread. Default interval 200 ms
    // matches Thetis clsTCISensorManager._rxIntervalMs (TCIServer.cs:491 [v2.10.3.13]).
    // Timer is started in start() and stopped in stop() so it fires only when the
    // server is running.
    //
    // Phase 19 stub: emits placeholder rx_sensors:0,-100.0; to each subscribed
    // client. Phase 24+ wires real RadioModel meter signals here.
    m_rxSensorTimer = new QTimer(this);
    m_rxSensorTimer->setInterval(200);  // default 200ms; updated by rx_sensors_enable:true,<ms>;
    connect(m_rxSensorTimer, &QTimer::timeout, this, [this]() {
        // From Thetis RxSensorsTimerCallback (TCIServer.cs:2587-2616 [v2.10.3.13]):
        // iterate listeners, call sendRxSensors / sendRxChannelSensors for each
        // enabled listener.
        //
        // Phase 3J-1 closeout Item 15 (2026-05-12): pull real S-meter dBm from
        // WDSP via RxChannel::getMeter(RxMeterType::SignalAvg).  Matches
        // Thetis's CalculateRXMeter rx1Main_sig at dsp.cs:932-942 [v2.10.3.13]
        // (RXA_S_AV == SignalAvg).  Same value MeterPoller emits to VfoWidget
        // -- single source of truth for the S-meter.  Falls back to -140 dBm
        // (WDSP noise floor convention) if WDSP isn't initialized or the
        // channel doesn't exist yet.
        //
        // RXOffset port (2026-05-20): apply the same Thetis-faithful offset
        // MeterPoller uses for the SMeter/MeterWidget paths, so TCI clients
        // see the same dBm number as the on-screen S-meter.  Cite: Thetis
        // console.cs:46824 [v2.10.3.13] which adds `+ offset` to every
        // CalculateRXMeter(SIGNAL_STRENGTH/AVG_SIGNAL_STRENGTH) read in
        // the MultiMeter2UpdateRX1 loop (which also feeds TCIServer
        // sensors via Display.tciRX1Sig).  Without this, Longpath's TCI
        // clients would see raw ADC dBFS while the GUI shows antenna dBm.
        double rx1Dbm = -140.0;
        // Longpath 2026-12-14: an einem Radio, das selbst rechnet (Flex),
        // gibt es keinen WDSP-Kanal -- TCI meldete dort fest -140, waehrend
        // das S-Meter am Mac S9+6 zeigte. Dieselbe Quelle wie MeterPoller
        // (setFremdeEmpfangsquelle): der Pegel der Maschine, ohne Offset.
        const std::optional<double> flexDbm = m_model ? m_model->flexPegelDbm() : std::nullopt;
        if (flexDbm) {
            rx1Dbm = *flexDbm;
        } else if (m_model) {
            if (auto* wdsp = m_model->wdspEngine()) {
                if (auto* rx = wdsp->rxChannel(0)) {
                    rx1Dbm = rx->getMeter(RxMeterType::SignalAvg)
                           + m_model->rxMeterOffsetDb();
                }
            }
        }

        // PA-Temperatur fuer die App (Longpath 2026-12-15), wie die Flex-
        // Bruecke: pa_sensors:<volt>,<grad>; einmal je Sekunde. Dieselbe
        // Zahl wie „PA 21.3°C" in der Fussleiste (RadioStatus). Volt meldet
        // Longpath nicht, das Feld bleibt leer. Nur verbunden und gemessen.
        QString paRahmen;
        if (m_model && m_model->connectionState() == Longpath::ConnectionState::Connected) {
            const double grad = m_model->radioStatus().paTemperatureCelsius();
            if (std::isfinite(grad) && grad != 0.0
                && (!m_paSensorZeit.isValid() || m_paSensorZeit.elapsed() >= 1000)) {
                m_paSensorZeit.start();
                paRahmen = QStringLiteral("pa_sensors:,%1;").arg(grad, 0, 'f', 1);
            }
        }

        for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
            auto& session = it.value();
            if (!session->rxSensorsEnabled) { continue; }

            // From Thetis: sendRxSensors(0, rx1Main_sig) (TCIServer.cs:2600 [v2.10.3.13])
            const QString frame = TciSensorManager::formatRxSensors(0, rx1Dbm);
            session->sendQueue.push(TciSendQueue::Priority::Control, frame);

            // Also emit the channel form (dual-emit pattern).
            // From Thetis: sendRxChannelSensors(0, 0, sig, avg, peak) (TCIServer.cs:2601 [v2.10.3.13])
            const QString chanFrame = TciSensorManager::formatRxChannelSensors(0, 0, rx1Dbm);
            session->sendQueue.push(TciSendQueue::Priority::Control, chanFrame);

            // Signal Peak / Max Bin / Rauschflur aus dem MeterPoller
            // (2026-12-09), vorher dreimal Avg.
            for (const QString& f : rxZusatzRahmen(rx1Dbm)) {
                session->sendQueue.push(TciSendQueue::Priority::Control, f);
            }
            if (!paRahmen.isEmpty()) {
                session->sendQueue.push(TciSendQueue::Priority::Control, paRahmen);
            }
        }
    });

    // ── Phase 3J-1 bench fix (2026-05-10): TX_CHRONO timer ────────────────────
    //
    // Ported from AetherSDR src/core/TciServer.cpp (verified working with
    // WSJT-X).  One TCI TX block is 2048 floats == 1024 stereo frames at
    // 48 kHz == 21.333 ms.  A fixed 21 ms QTimer runs ~1.6% fast and warps
    // digital-mode tones, so we poll more frequently (5 ms) and emit frames
    // from a monotonic elapsed-time accumulator.
    m_txChronoTimer = new QTimer(this);
    m_txChronoTimer->setTimerType(Qt::PreciseTimer);
    m_txChronoTimer->setInterval(5);  // kTxChronoPollMs — poll faster than period
    connect(m_txChronoTimer, &QTimer::timeout, this, [this]() {
        // Local copy guards against onClientDisconnected nulling the pointer
        // between the check and the send (race with main-thread disconnect).
        QWebSocket* client = m_txChronoClient.data();
        if (!client) { m_txChronoTimer->stop(); return; }

        if (!m_txChronoClock.isValid()) {
            m_txChronoClock.start();
            return;
        }

        // kTxChronoPeriodNs = 1024 stereo frames * 1e9 / 48000 Hz
        constexpr qint64 kTxChronoPeriodNs = (1024LL * 1000000000LL) / 48000LL;
        m_txChronoAccumNs += m_txChronoClock.nsecsElapsed();
        m_txChronoClock.restart();

        while (m_txChronoAccumNs >= kTxChronoPeriodNs) {
            sendTxChronoFrame(client);
            m_txChronoAccumNs -= kTxChronoPeriodNs;
        }
    });

    // Phase 19: TX sensor broadcast timer.
    //
    // From Thetis TCIServer.cs:2569-2581 [v2.10.3.13] — setTxSensorsEnabled
    // creates a System.Threading.Timer(TxSensorsTimerCallback, null, 0, intervalMs)
    // when enabled is true.
    //
    // Longpath equivalent: a QTimer on the main thread. Default interval 200 ms
    // matches Thetis clsTCISensorManager._txIntervalMs (TCIServer.cs:492 [v2.10.3.13]).
    // Timer is started in start() and stopped in stop(). Phase 24+ gates on MOX
    // state (m_txAudioActiveClient / RadioModel::moxChanged).
    //
    // Phase 19 stub: always-on; emits placeholder tx_sensors:0,-100.0,0.0,0.0,1.0;
    // to each subscribed client. TODO Phase 24+: gate on MOX + wire real TX meters.
    m_txSensorTimer = new QTimer(this);
    m_txSensorTimer->setInterval(200);  // default 200ms; updated by tx_sensors_enable:true,<ms>;
    connect(m_txSensorTimer, &QTimer::timeout, this, [this]() {
        // From Thetis TxSensorsTimerCallback (TCIServer.cs:2618-2628 [v2.10.3.13]):
        // iterate listeners, call sendTxSensors for each enabled listener.
        //
        // Phase 3J-1 closeout Item 14 (2026-05-12): MOX gate.  Thetis only
        // emits TX sensors while the radio is keyed; the all-on default
        // floods listeners with spurious zero-power frames at idle and
        // wastes 5 frames/sec × clients of bandwidth.  Gate on
        // RadioStatus::isTransmitting (covers MOX from any PTT source, not
        // just TCI-mutex-holder).  No-clients fast-path also skips work.
        if (!m_model || !m_model->radioStatus().isTransmitting()) {
            return;
        }

        // Phase 3J-1 closeout Item 15 (2026-05-12): pull real readings:
        //   mic level:   WDSP TXA MicAvg (dBm convention matches RX side)
        //   fwd watts:   RadioStatus::forwardPowerWatts (from PA-meter loop)
        //   peak watts:  RadioStatus::forwardPowerWatts (no separate peak
        //                tracker in Longpath yet; emit current = peak)
        //   SWR:         RadioStatus::swrRatio (1.0 minimum)
        // From Thetis cmaster/dsp.cs:999-1029 [v2.10.3.13] CalculateTXMeter
        // (TXA_MIC_AV) and console.cs PA-meter loop powerChanged.
        // TxChannel doesn't expose a getMeter() overload like RxChannel
        // does -- callers go through GetTXAMeter directly (see MeterPoller
        // pattern at MeterPoller.cpp:321-323).  WdspEngine::kTxChannelId is
        // WDSP.id(1,0) per Thetis dsp.cs:926-944.  Only call when the TX
        // channel exists to avoid a WDSP nullptr deref against an
        // unallocated stage.
        double micDbm = -140.0;
        if (auto* wdsp = m_model->wdspEngine()) {
            if (wdsp->txChannel(WdspEngine::kTxChannelId) != nullptr) {
                micDbm = GetTXAMeter(WdspEngine::kTxChannelId,
                                     static_cast<int>(TxMeterType::MicAvg));
            }
        }
        const double fwdWatts  = m_model->radioStatus().forwardPowerWatts();
        const double swrRatio  = m_model->radioStatus().swrRatio();
        // ALC wie am Mac (MeterPoller: TxAlc -> TXA_ALC_AV). Ohne TX-Kanal
        // gibt es keinen Wert, und dann geht auch keine Zeile hinaus.
        double alcDb = 0.0;
        bool   alcDa = false;
        if (auto* wdsp = m_model->wdspEngine()) {
            if (wdsp->txChannel(WdspEngine::kTxChannelId) != nullptr) {
                alcDb = GetTXAMeter(WdspEngine::kTxChannelId,
                                    static_cast<int>(TxMeterType::AlcAvg));
                alcDa = true;
            }
        }

        for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
            auto& session = it.value();
            if (!session->txSensorsEnabled) { continue; }

            // From Thetis: sendTxSensors(0, micLevelDbm, powerWatts, peakPowerWatts, swr)
            // (TCIServer.cs:2625 [v2.10.3.13])
            const QString frame = TciSensorManager::formatTxSensors(
                0, micDbm, fwdWatts, fwdWatts, swrRatio);
            session->sendQueue.push(TciSendQueue::Priority::Control, frame);
            if (session->txAlcEnabled && alcDa) {
                session->sendQueue.push(TciSendQueue::Priority::Control,
                                        TciSensorManager::formatTxAlc(0, alcDb));
            }
        }
    });

    // Phase 3J-1 review P2.3: wire the DSP-thread audio tap and the IQ tap at
    // construction time via the shared helper.  The helper is also called from
    // start() so that a stop() → start() cycle reconnects the taps that stop()
    // explicitly severs.
    hookAudioAndIqTaps();

    // Phase 3J-1 closeout (2026-05-22): wire SliceModel signals into the TCI
    // broadcast queue so operator-side tuning / mode / filter / AGC changes
    // propagate to connected clients.  Bench bug: client showed init-burst
    // freq but did not see the local VFO move after connect.
    // From Thetis TCIServer.cs:6730-6790 [v2.10.3.15] -- the +40 Console
    // event subscriptions that drive sendXxx on every property change.
    hookSliceBroadcasts();

    // Radio-global ChangedHandlers (MOX, TUN, MON, AF volume, IQ sample
    // rate, connection state, RX2 enable) -- the slice-agnostic counterparts
    // to hookSliceBroadcasts above.  See hookGlobalBroadcasts implementation
    // for the per-handler Thetis cite chain.
    hookGlobalBroadcasts();
}

// ── hookAudioAndIqTaps() ─────────────────────────────────────────────────────
//
// Phase 3J-1 review P2.3: extracted from the original constructor tap-wiring
// block.  Connect:
//   (a) RxChannel::audioFrameReady → TciServer::onAudioFrameReady
//       (Qt::DirectConnection — runs on the DSP thread)
//   (b) RadioModel::rawIqData → TciServer::onRawIqDataReceived
//       (Qt::QueuedConnection — marshals to main thread; see note below)
//
// This method is idempotent: if m_audioTapSources is non-empty the audio tap
// is already connected; if m_iqTapConnected is true the IQ tap is already
// connected.  The double-start guard in start() (m_server already non-null →
// return false) prevents re-entry in production, but idempotency here is the
// belt to the suspenders.
//
// Called from: constructor AND start().
// Taps are severed in stop():
//   - audio: QObject::disconnect(rxCh, nullptr, this, nullptr) for each source
//   - IQ:    QObject::disconnect(m_model, nullptr, this, nullptr)
// After stop() + start() this method reconnects them.

void TciServer::hookAudioAndIqTaps()
{
    if (!m_model) { return; }

    // ── (a) RX audio tap ────────────────────────────────────────────────────
    //
    // Phase 16 Task 16.3 (sub-commit c): hook the RX audio tap from RxChannel.
    // WdspEngine may not be initialized yet at call time. We connect
    // once it is, then hook audioFrameReady with Qt::DirectConnection so the
    // slot runs on the DSP thread and can push into AudioRingSpsc non-blockingly.
    //
    // Idempotency guard: if m_audioTapSources is already non-empty, the tap is
    // connected — skip to avoid double-signal.
    if (m_audioTapSources.isEmpty()) {
        WdspEngine* wdsp = m_model->wdspEngine();
        if (wdsp) {
            auto hookAudioTap = [this, wdsp]() {
                RxChannel* rxCh = wdsp->rxChannel(0);
                if (rxCh && !m_audioTapSources.contains(rxCh)) {
                    connect(rxCh, &RxChannel::audioFrameReady,
                            this, &TciServer::onAudioFrameReady,
                            Qt::DirectConnection);
                    // Phase 26 review finding #4: track so stop() can
                    // explicitly disconnect before tearing down TciServer state.
                    m_audioTapSources.append(rxCh);
                    qCInfo(lcTci) << "TciServer: RX audio tap connected to RxChannel 0";
                }
            };

            if (wdsp->isInitialized()) {
                hookAudioTap();
            } else {
                // Phase 3J-1 bench fix (2026-05-10): use Qt::QueuedConnection so
                // this lambda fires on the next event-loop tick rather than
                // synchronously during emit.  Two listeners are registered on
                // WdspEngine::initializedChanged:
                //   (1) TciServer (this one, registered at MainWindow ctor time)
                //   (2) RadioModel::connectToRadio at RadioModel.cpp:1525 — its
                //       lambda calls m_wdspEngine->createRxChannel(0, ...).
                // (1) is registered FIRST and with the default AutoConnection
                // (== DirectConnection on same thread) would fire synchronously
                // BEFORE (2), at which point wdsp->rxChannel(0) is still null —
                // the audio tap then silently no-ops and never re-arms, leaving
                // the TCI audio drain with nothing to feed.  Forcing this
                // listener onto the queued path lets (2) complete inside the
                // synchronous emit, after which our singleShot-style queued
                // lambda finds the freshly-created RxChannel and hooks it.
                m_wdspInitConn = connect(wdsp, &WdspEngine::initializedChanged,
                                         this, [this, hookAudioTap](bool init) {
                    if (init) {
                        hookAudioTap();
                        disconnect(m_wdspInitConn);
                    }
                }, Qt::QueuedConnection);
            }
        }
    }

    // ── (b) IQ tap ───────────────────────────────────────────────────────────
    //
    // Phase 18 Task 18.1: hook the IQ tap from RadioModel::rawIqData.
    // We use Qt::QueuedConnection so the slot always fires on the main thread
    // (TciServer owner thread).  RadioModel emits rawIqData on the FFT worker
    // thread; m_clients and QWebSocket must only be accessed on the main thread.
    // The QVector is implicitly shared so the queued copy is O(1).
    // Divergence from design doc §Phase 18 Qt::DirectConnection noted here.
    //
    // Idempotency guard: m_iqTapConnected — reset in stop(), set here.
    if (!m_iqTapConnected) {
        connect(m_model, &RadioModel::rawIqData,
                this, &TciServer::onRawIqDataReceived,
                Qt::QueuedConnection);
        m_iqTapConnected = true;
        qCInfo(lcTci) << "TciServer: IQ tap connected to RadioModel::rawIqData";

        // ── Spektrum-Abgriff (Longpath-eigen, 2026-09-30) ────────────────────
        //
        // Der Server hat die fertigen dBm-Bins ohnehin: FFTEngine rechnet sie
        // für den Panadapter und meldet sie über fftReady. Sie an einen
        // Client weiterzugeben kostet nichts — verglichen damit, ihn den
        // rohen I/Q-Strom ziehen und selbst eine FFT rechnen zu lassen.
        //
        // Der Abgriff hängt am MODELL, nicht an einer FFTEngine (2026-11-03).
        // Bis dahin holte ensureFftTap() beim ersten spectrum_start die
        // Engine von Strom 0 nach — und die rechnet nur für OpenHPSDR-Geräte.
        // An der Flex (Bild kommt fertig von der Maschine) und an der SunSDR
        // (eigene Engine mit Pseudo-Stromnummer) feuerte deren fftReady nie:
        // "Spektrum-Abgriff an FFTEngine::fftReady" stand im Protokoll, und
        // es kamen 0 Rahmen in 8 s (gemessen 2026-11-02, während Longpath
        // selbst ein lebendes 40-m-Bild zeigte). Verbunden ist nicht erreicht.
        //
        // RadioModel::spektrumBereit wird von jeder Quelle gefüttert
        // (MainWindow::verbindeSpektrumMeldung, RadioModel::startFlexStreams).
        // AutoConnection: die FFTEngine sendet vom FFT-Faden, die Flex vom
        // Hauptfaden; m_clients und QWebSocket gehören dem Hauptfaden, also
        // landet der Aufruf in beiden Fällen dort. Der QVector ist implizit
        // geteilt, die Kopie also billig. Das Modell gibt es beim Serverstart
        // — anders als die Engine — längst, und stop() trennt es mit allen
        // anderen Modellverbindungen, so dass start() hier neu anhängt.
        connect(m_model, &RadioModel::spektrumBereit,
                this, &TciServer::onSpektrumBereit);
        qCInfo(lcTci) << "TciServer: Spektrum-Abgriff an RadioModel::spektrumBereit";
    }
}

// ── hookSliceBroadcasts() / wireSliceForBroadcast() ──────────────────────────
//
// Phase 3J-1 closeout (2026-05-22): bench bug fix.  Header comments document
// the architectural intent and the upstream Thetis cite chain
// (TCIServer.cs:6730-6790 [v2.10.3.15]).

// ── Antennen (2026-11-29, Longpath-eigen, fuer die App) ────────────────
//
// Die beiden Zeilen, die sowohl als Antwort als auch als Meldung an alle
// hinausgehen. EINE Stelle fuer das Format, damit Antwort und Meldung
// nicht auseinanderlaufen.
namespace {

QString antennenListenZeile(RadioModel* m)
{
    // `|` trennt die Namen, `,` die beiden Listen: ein Name wie RX_A
    // enthaelt kein `|`, und TciFeld::sicher nimmt `;` und `,` heraus.
    auto liste = [m](bool senden) {
        QStringList out;
        if (m) {
            for (const QString& n : m->verfuegbareAntennen(senden)) {
                out << TciFeld::sicher(n).remove(QLatin1Char('|'));
            }
        }
        return out.join(QLatin1Char('|'));
    };
    return QStringLiteral("antenna_list:%1,%2;").arg(liste(false), liste(true));
}

QString antennenIstZeile(const SliceModel* s, int trx)
{
    return QStringLiteral("antenna_ist:%1,%2,%3;")
        .arg(trx)
        .arg(TciFeld::sicher(s ? s->rxAntenna() : QString{}),
             TciFeld::sicher(s ? s->txAntenna() : QString{}));
}

}  // namespace

void TciServer::hookSliceBroadcasts()
{
    if (!m_model || !m_protocol) {
        return;
    }

    // Wire each existing slice.  Idempotent: wireSliceForBroadcast skips
    // slices already in m_broadcastWiredSlices.
    const auto existingSlices = m_model->slices();
    for (SliceModel* slice : existingSlices) {
        if (slice) {
            wireSliceForBroadcast(slice, slice->sliceIndex());
        }
    }

    // Connect once -- new slices added after TciServer construction get wired
    // via this lambda.  RadioModel::sliceAdded fires after the slice is
    // pushed into m_slices, so sliceById(index) returns the live pointer.
    connect(m_model, &RadioModel::sliceAdded, this, [this](int index) {
        if (auto* slice = m_model->sliceById(index)) {
            wireSliceForBroadcast(slice, index);
        }
    });

    // Antennenliste (2026-11-29): die Flex nennt ihre erst nach dem
    // Anmelden, und ein anderes Geraet hat andere Buchsen. Beides geht an
    // alle Clients, damit die App nie eine Antenne anbietet, die es nicht
    // gibt.
    connect(m_model, &RadioModel::antennenListeGeaendert, this, [this]() {
        if (m_protocol) {
            m_protocol->enqueueLocalBroadcast(antennenListenZeile(m_model));
        }
    });
    connect(m_model, &RadioModel::currentRadioChanged, this,
            [this](const Longpath::RadioInfo&) {
        if (m_protocol) {
            m_protocol->enqueueLocalBroadcast(antennenListenZeile(m_model));
        }
    });

    // Codex review round 6, PR #293: a TX handoff changes tx_frequency
    // without anybody tuning anything.
    //
    // tx_frequency is now sourced from whichever slice drives the
    // transmitter, so moving TX from A to B changes it even though neither
    // slice's frequency moved. Without this, a client would keep the old
    // value until the new TX slice happened to be retuned, which on a parked
    // slice could be never.
    //
    // Uses the untagged tx_frequency path deliberately: the transmitter can
    // be handed to Slice C or beyond, which are internal and have no trx:N on
    // the wire, so re-publishing the full VFO triplet here would announce a
    // receiver the client was never told about. tx_frequency carries no
    // receiver index and is correct for any slice.
    if (TxSliceArbiter* arb = m_model->txSliceArbiter()) {
        connect(arb, &TxSliceArbiter::txBoundSliceChanged, this,
                [this](int /*oldId*/, int newId) {
            SliceModel* slice = m_model ? m_model->sliceById(newId) : nullptr;
            if (!slice || !m_protocol) { return; }
            m_protocol->enqueueLocalBroadcastTxFrequency(
                static_cast<qint64>(slice->frequency()));
        });
    }

    // ── Master notch enable (rx_nf_enable:, BOTH rx indices) ────────────────
    // Source: Thetis console.TNFChangedHandlers subscription at
    // TCIServer.cs:6771 [v2.10.3.15], routed to OnTnfChanged
    // (TCIServer.cs:7686-7696 [v2.10.3.15]) which calls NfChanged on every
    // listener; NfChanged sends sendRxNfEnable(0, ...) AND
    // sendRxNfEnable(1, ...) (TCIServer.cs:1315-1320 [v2.10.3.15]) because
    // the flag is global despite the per-rx command shape.  GetMNF returns
    // TNFActive for either index:
    //   // mnf enabled globally  [original inline comment from console.cs:52319]
    //
    // Wired HERE and not in wireSliceForBroadcast because NotchModel is
    // radio-global: wireSliceForBroadcast runs once per slice, so the same
    // connect placed there would emit N frame pairs per flip.
    if (!m_notchBroadcastWired) {
        if (NotchModel* notch = m_model->notchModel()) {
            connect(notch, &NotchModel::globalEnabledChanged, this,
                    [this](bool on) {
                        const QString boolStr = on ? QStringLiteral("true")
                                                   : QStringLiteral("false");
                        m_protocol->enqueueLocalBroadcast(
                            QStringLiteral("rx_nf_enable:0,%1;").arg(boolStr));
                        m_protocol->enqueueLocalBroadcast(
                            QStringLiteral("rx_nf_enable:1,%1;").arg(boolStr));
                    });
            // Die Kerben selbst fuer die App (2026-12-12): jede Aenderung,
            // egal von wo (Mac, App, Wiederherstellen), geht als ganze
            // Liste an alle -- es sind selten mehr als ein paar.
            const auto kerbenMelden = [this]() {
                m_protocol->enqueueLocalBroadcast(notchIstZeile());
            };
            connect(notch, &NotchModel::notchAdded, this, kerbenMelden);
            connect(notch, &NotchModel::notchChanged, this, kerbenMelden);
            connect(notch, &NotchModel::notchRemoved, this, kerbenMelden);
            connect(notch, &NotchModel::notchesReset, this, kerbenMelden);
            connect(notch, &NotchModel::globalEnabledChanged, this, kerbenMelden);
            m_notchBroadcastWired = true;
        }
    }
    // Band Stack fuer die App (2026-12-12): jede Aenderung als ganze
    // Liste des Bands der aktiven Scheibe an alle.
    if (!m_bandstapelBroadcastWired) {
        if (BandStackController* stapel = m_model->bandStack()) {
            connect(stapel, &BandStackController::changed, this, [this]() {
                m_protocol->enqueueLocalBroadcast(bandstapelIstZeile());
            });
            m_bandstapelBroadcastWired = true;
        }
    }
}

// Codex review round 6, PR #293. See TciProtocol::enqueueLocalBroadcastVfo.
bool TciServer::sliceDrivesTx(int sliceId) const
{
    if (!m_model) { return false; }
    const TxSliceArbiter* arb = m_model->txSliceArbiter();
    if (!arb) {
        // No arbiter means single-slice, where slice 0 is the transmitter by
        // construction. Preserves the pre-3F behaviour rather than silently
        // dropping tx_frequency for every client on a one-slice radio.
        return sliceId == 0;
    }
    return arb->txBoundSliceId() == sliceId;
}

void TciServer::wireSliceForBroadcast(SliceModel* slice, int sliceId)
{
    if (!slice || !m_protocol) {
        return;
    }

    // Only the receivers this server actually advertises get TAGGED frames.
    // Codex review round 6, PR #293.
    //
    // The init burst negotiates trx_count:2, and Phase 3J-1 design doc §1.2
    // records that as a locked decision with Slice C/D/E internal. This
    // function wired every slice it found regardless, so a five-slice radio
    // pushed unsolicited vfo, modulation, rx_filter_band and gain frames
    // tagged receiver 2, 3 and 4 at clients that had sized their state from
    // the 2 we told them. Well-formed frames outside the negotiated surface
    // are worse than no frames: a strict client may reject the session, and a
    // lenient one silently keeps state it will never be asked about.
    //
    // Clamped rather than raising the count, because the count is the locked
    // half of the decision and raising it means widening the per-receiver
    // init burst to match. That is the "advanced-user opt-in to trx_count:4"
    // the design doc puts out of scope, not a review fix.
    // Idempotency: skip if already wired.
    for (const auto& wp : m_broadcastWiredSlices) {
        if (wp.data() == slice) {
            return;
        }
    }
    m_broadcastWiredSlices.append(QPointer<SliceModel>(slice));

    // RX-Equalizer fuer die App (2026-12-12): nur die aktive Scheibe zaehlt,
    // wie im EqApplet.
    {
        const auto eqMelden = [this, slice]() {
            if (m_model && m_model->activeSlice() == slice) {
                m_protocol->enqueueLocalBroadcast(rxEqIstZeile());
            }
        };
        connect(slice, &SliceModel::rxEqEnabledChanged, this, eqMelden);
        connect(slice, &SliceModel::rxEqPreampDbChanged, this, eqMelden);
        connect(slice, &SliceModel::rxEqBandDbChanged, this, eqMelden);
    }

    const bool exposed =
        (sliceId >= 0 && sliceId < TciProtocol::kExposedReceiverCount);

    // Helper: a string-format frame template used by most one-shot handlers.
    // Each connect() captures the sliceId by value so per-slice routing is
    // stable across slice add/remove cycles.

    // ── VFO frequency (the bench bug repro) ─────────────────────────────────
    // Routes through the coalescer (Layer 3 dedup) because rotary-encoder
    // spin can fire dozens of frequencyChanged signals per second.
    // Source: Thetis Console.CentreFrequencyHandlers / TXFrequncyChangedHandlers
    // subscription at TCIServer.cs:6731 + 6757 [v2.10.3.15], routed to
    // OnCentreFrequencyChanged + OnTXFrequencyChanged.
    //
    // An unexposed slice still reaches the untagged tx_frequency pair when it
    // holds the transmitter. Those two frames carry no receiver index, so they
    // are the one thing about Slice C the wire may legitimately hear, and
    // dropping them would mean a client following tx_frequency froze the
    // moment the operator handed TX to an internal slice and tuned it.
    connect(slice, &SliceModel::frequencyChanged, this,
            [this, sliceId, exposed](double freq) {
                const auto hz = static_cast<qint64>(freq);
                if (exposed) {
                    m_protocol->enqueueLocalBroadcastVfo(
                        sliceId, hz, sliceDrivesTx(sliceId));
                } else if (sliceDrivesTx(sliceId)) {
                    m_protocol->enqueueLocalBroadcastTxFrequency(hz);
                }
            });

    // Everything below this point is tagged with a receiver index, so it
    // stops at the advertised count.
    if (!exposed) {
        qCDebug(lcTci) << "TciServer: slice" << sliceId
                       << "is beyond trx_count"
                       << TciProtocol::kExposedReceiverCount
                       << "- tagged frames suppressed (internal slice)";
        return;
    }

    // ── Antenne (antenna_ist:, Longpath-eigen, 2026-11-29) ─────────────────
    // Gleich, wer umschaltet -- Kopfleiste, RX-Panel, Bandwechsel (die
    // Alex-Tabelle fuehrt die Antenne je Band), die Flex selbst oder ein
    // anderer TCI-Client: alle Clients hoeren davon.
    connect(slice, &SliceModel::rxAntennaChanged, this,
            [this, slice, sliceId](const QString&) {
                m_protocol->enqueueLocalBroadcast(antennenIstZeile(slice, sliceId));
            });
    connect(slice, &SliceModel::txAntennaChanged, this,
            [this, slice, sliceId](const QString&) {
                m_protocol->enqueueLocalBroadcast(antennenIstZeile(slice, sliceId));
            });

    // ── DSP mode (modulation: line) ─────────────────────────────────────────
    // Source: Thetis ModeChangedHandlers (implicit via Console.RX1DSPMode/
    // RX2DSPMode setter side effects); the TCI server re-reads via sendMode.
    // Longpath fires SliceModel::dspModeChanged directly; we re-read via
    // SliceModel::modeName for the canonical uppercase string used by TCI.
    connect(slice, &SliceModel::dspModeChanged, this,
            [this, sliceId](Longpath::DSPMode mode) {
                const QString modeStr = SliceModel::modeName(mode);
                // Mit „CWL/CWU becomes CW" wie jede andere Modusmeldung
                // (TciProtocol::tciModeForWire, 2026-11-10).
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("modulation:%1,%2;").arg(sliceId).arg(
                        TciProtocol::tciModeForWire(modeStr)));
            });

    // ── Filter (rx_filter_band: line) ───────────────────────────────────────
    // Source: Thetis console.FilterChangedHandlers at TCIServer.cs:6732
    // [v2.10.3.15] routed to OnFilterChanged.
    connect(slice, &SliceModel::filterChanged, this,
            [this, sliceId](int low, int high) {
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rx_filter_band:%1,%2,%3;")
                        .arg(sliceId).arg(low).arg(high));
            });

    // ── AGC mode (agc_mode: line) ───────────────────────────────────────────
    // Source: Thetis AGCModeChangedHandlers at TCIServer.cs:6763 [v2.10.3.15]
    // routed to OnAGCModeChanged.  Re-read via the RadioModel Q_INVOKABLE
    // shim then run through TciProtocol::tciAgcModeForWire to produce the
    // lowercase wire token Thetis emits via agcModeToTciMode
    // (TCIServer.cs:2260-2279 [v2.10.3.15]).  Review P2 #2 fix (2026-05-22):
    // without the normalize step, broadcasts read "agc_mode:0,MED;" instead
    // of "agc_mode:0,normal;".
    connect(slice, &SliceModel::agcModeChanged, this,
            [this, sliceId](Longpath::AGCMode) {
                QString modeStr;
                QMetaObject::invokeMethod(m_model, "agcMode",
                                          Qt::DirectConnection,
                                          Q_RETURN_ARG(QString, modeStr),
                                          Q_ARG(int, sliceId));
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("agc_mode:%1,%2;")
                        .arg(sliceId)
                        .arg(TciProtocol::tciAgcModeForWire(modeStr)));
            });

    // ── AGC gain (agc_gain: line) ───────────────────────────────────────────
    // Source: Thetis AGCGainChangedHandlers at TCIServer.cs:6752 [v2.10.3.15]
    // routed to OnAGCGainChanged. The handler is invoked from ptbRF_Scroll
    // with ptbRF.Value (console.cs, "AGCGainChangedHandlers?.Invoke(1,
    // _old_rx1_agc_gain, ptbRF.Value)") -- the AGC-T / WDSP AGC top, which
    // is SliceModel::rfGain here. Until 2026-09-03 this listened to
    // agcThresholdChanged and broadcast the -160..2 dB threshold point as
    // agc_gain; see RadioModel::setAgcGain for the full Thetis chain.
    connect(slice, &SliceModel::rfGainChanged, this,
            [this, sliceId](int gain) {
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("agc_gain:%1,%2;").arg(sliceId).arg(gain));
            });

    // ── Squelch enable / level ─────────────────────────────────────────────
    // Source: Thetis SQLChangedHandlers + SQLLevelChangedHandlers at
    // TCIServer.cs:6768-6769 [v2.10.3.15] routed to OnSqlChanged / OnSqlLevelChanged.
    connect(slice, &SliceModel::ssqlEnabledChanged, this,
            [this, sliceId](bool on) {
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("sql_enable:%1,%2;")
                        .arg(sliceId)
                        .arg(on ? QStringLiteral("true") : QStringLiteral("false")));
            });
    connect(slice, &SliceModel::ssqlThreshChanged, this,
            [this, sliceId](double dB) {
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("sql_level:%1,%2;").arg(sliceId).arg(static_cast<int>(dB)));
            });

    // ── Lock (lock: + vfo_lock: lines) ──────────────────────────────────────
    // Source: Thetis VfoALockChangedHandlers + VfoBLockChangedHandlers at
    // TCIServer.cs:6766-6767 [v2.10.3.15] routed to OnVfoALockChanged /
    // OnVfoBLockChanged.  Longpath collapses per-channel lock onto the slice;
    // emit both the lock:rx form and the vfo_lock:rx,chan cross-product so
    // clients tracking either format see the change.
    connect(slice, &SliceModel::lockedChanged, this,
            [this, sliceId](bool locked) {
                const QString boolStr = locked ? QStringLiteral("true")
                                                : QStringLiteral("false");
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("lock:%1,%2;").arg(sliceId).arg(boolStr));
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("vfo_lock:%1,0,%2;").arg(sliceId).arg(boolStr));
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("vfo_lock:%1,1,%2;").arg(sliceId).arg(boolStr));
            });

    // ── Mute (rx_mute: line) ────────────────────────────────────────────────
    // Source: Thetis MuteChangedHandlers at TCIServer.cs:6743 [v2.10.3.15]
    // routed to OnMuteChanged; Longpath's per-slice mute flows through
    // SliceModel::mutedChanged.
    connect(slice, &SliceModel::mutedChanged, this,
            [this, sliceId](bool on) {
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rx_mute:%1,%2;")
                        .arg(sliceId)
                        .arg(on ? QStringLiteral("true") : QStringLiteral("false")));
            });

    // ── RIT enable / offset ─────────────────────────────────────────────────
    // Source: Thetis RITChangedHandlers + RITValueChangedHandlers at
    // TCIServer.cs:6753 + 6755 [v2.10.3.15] routed to OnRITChanged /
    // OnRITValueChanged.  Thetis treats RIT as radio-global; Longpath
    // SliceModel exposes ritEnabledChanged / ritHzChanged per slice.  The
    // RadioModel::ritEnable() / ritOffset() Q_INVOKABLE shims return the
    // active-slice value, so a per-slice signal emits a single notification
    // that matches the radio-global semantic clients expect.
    connect(slice, &SliceModel::ritEnabledChanged, this,
            [this, sliceId](bool on) {
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rit_enable:%1,%2;")
                        .arg(sliceId)
                        .arg(on ? QStringLiteral("true") : QStringLiteral("false")));
            });
    connect(slice, &SliceModel::ritHzChanged, this,
            [this, sliceId](int hz) {
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rit_offset:%1,%2;").arg(sliceId).arg(hz));
            });

    // ── XIT enable / offset ─────────────────────────────────────────────────
    // Source: Thetis XITChangedHandlers + XITValueChangedHandlers at
    // TCIServer.cs:6754 + 6756 [v2.10.3.15] routed to OnXITChanged /
    // OnXITValueChanged.  Same per-slice/global divergence as RIT.
    connect(slice, &SliceModel::xitEnabledChanged, this,
            [this, sliceId](bool on) {
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("xit_enable:%1,%2;")
                        .arg(sliceId)
                        .arg(on ? QStringLiteral("true") : QStringLiteral("false")));
            });
    connect(slice, &SliceModel::xitHzChanged, this,
            [this, sliceId](int hz) {
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("xit_offset:%1,%2;").arg(sliceId).arg(hz));
            });

    // ── Balance / audio pan (rx_balance: line) ─────────────────────────────
    // Source: Thetis BalanceChangedHandlers at TCIServer.cs:6747 [v2.10.3.15]
    // routed to OnBalanceChanged.  Thetis emits two frames per slice (chan 0
    // and chan 1) via sendRxBalance at TCIServer.cs:2187-2191 [v2.10.3.13]
    // with the 40.0 - (pan * 0.8) transform.  Longpath's audioPan is already
    // F2 dB in TCI space (mock + production parity); emit both channels.
    connect(slice, &SliceModel::audioPanChanged, this,
            [this, sliceId](double pan) {
                const QString balStr = QString::number(pan, 'f', 2);
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rx_balance:%1,0,%2;").arg(sliceId).arg(balStr));
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rx_balance:%1,1,%2;").arg(sliceId).arg(balStr));
            });

    // ── NB (Noise Blanker) -- rx_nb_enable ─────────────────────────────────
    // Source: Thetis NBChangedHandlers at TCIServer.cs:6760 [v2.10.3.15]
    // routed to OnNbChanged.  Longpath's nbModeChanged carries a NbMode enum
    // (None / NB / NB2 / SNB); any non-None mode reports "enabled" to TCI per
    // sendRxNbEnable at TCIServer.cs:1901-1905 [v2.10.3.13].  Production
    // SliceModel exposes the enum directly; treat None as off.
    connect(slice, &SliceModel::nbModeChanged, this,
            [this, sliceId](Longpath::NbMode mode) {
                const bool on = (mode != Longpath::NbMode::Off);
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rx_nb_enable:%1,%2;")
                        .arg(sliceId)
                        .arg(on ? QStringLiteral("true") : QStringLiteral("false")));
            });

    // ── NR (Noise Reduction) + ANF (Automatic Notch) -- single signal ──────
    // Source: Thetis NRChangedHandlers + ANFChangedHandlers at
    // TCIServer.cs:6759 + 6761 [v2.10.3.15].  We re-read the RadioModel
    // rxNr / rxNrIndex / rxAnf shims to emit Thetis-faithful tri-frame
    // (rx_nr_enable + rx_nr_enable_ex + rx_anf_enable) so the wire format
    // matches the init burst exactly.  Each emit uses tciAgcModeForWire-style
    // normalisation: any active NR slot is "on" via the Thetis "0 = off"
    // collapse already applied in buildInitialRadioStateLines.
    //
    // ANF rides along here because the NR slot changing can change what the
    // client should believe about the whole noise-reduction group, and the
    // init burst emits the three lines together.  It is no longer the ONLY
    // source: Sub-Epic J Task 1 gave ANF its own SliceModel::anfEnabled
    // Q_PROPERTY, independent of the activeNr slot enum, so activeNrChanged
    // stopped firing on a pure ANF toggle and rx_anf_enable went stale for
    // every connected client until the next reconnect.  The dedicated
    // anfEnabledChanged connect below this block is the live source now,
    // matching Thetis's separate ANFChangedHandlers subscription
    // (TCIServer.cs:6761 [v2.10.3.15]).  Emitting rx_anf_enable from both is
    // intentional and harmless: TCI notifications are idempotent state
    // reports, and keeping it here preserves the grouped tri-frame the init
    // burst golden pins.
    connect(slice, &SliceModel::activeNrChanged, this,
            [this, sliceId](Longpath::NrSlot /*slot*/) {
                bool nrOn = false;
                int  nrIdx = 0;
                bool anfOn = false;
                QMetaObject::invokeMethod(m_model, "rxNr",
                                          Qt::DirectConnection,
                                          Q_RETURN_ARG(bool, nrOn),
                                          Q_ARG(int, sliceId));
                if (nrOn) {
                    QMetaObject::invokeMethod(m_model, "rxNrIndex",
                                              Qt::DirectConnection,
                                              Q_RETURN_ARG(int, nrIdx),
                                              Q_ARG(int, sliceId));
                }
                QMetaObject::invokeMethod(m_model, "rxAnf",
                                          Qt::DirectConnection,
                                          Q_RETURN_ARG(bool, anfOn),
                                          Q_ARG(int, sliceId));
                const QString trueStr  = QStringLiteral("true");
                const QString falseStr = QStringLiteral("false");
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rx_nr_enable:%1,%2;")
                        .arg(sliceId).arg(nrOn ? trueStr : falseStr));
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rx_nr_enable_ex:%1,%2,%3;")
                        .arg(sliceId).arg(nrOn ? trueStr : falseStr).arg(nrIdx));
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rx_anf_enable:%1,%2;")
                        .arg(sliceId).arg(anfOn ? trueStr : falseStr));
            });

    // ── ANF (Automatic Notch) -- rx_anf_enable, own signal ─────────────────
    // Source: Thetis ANFChangedHandlers at TCIServer.cs:6761 [v2.10.3.15]
    // routed to OnAnfChanged.  Upstream subscribes to ANF separately from NR
    // because they are separate console controls; Longpath matched that
    // shape in Sub-Epic J Task 1 by giving ANF its own SliceModel property,
    // but the broadcast wiring was left hanging off activeNrChanged, which
    // that same change stopped firing on a pure ANF toggle.  So flipping ANF
    // from the DSP menu or a VFO flag moved the radio but told no connected
    // client, until reconnect.
    connect(slice, &SliceModel::anfEnabledChanged, this,
            [this, sliceId](bool on) {
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rx_anf_enable:%1,%2;")
                        .arg(sliceId)
                        .arg(on ? QStringLiteral("true") : QStringLiteral("false")));
            });

    // ── Per-receiver AF gain -- rx_volume ──────────────────────────────────
    // Source: Thetis console.RXGainChangedHandlers at TCIServer.cs:6780
    // [v2.10.3.15] routed to OnRxAfGainChanged (TCIServer.cs:7722-7733),
    // whose listener emits one frame for whichever receiver's gain actually
    // changed:
    //   int chan = is_subrx ? 1 : 0;
    //   double db = audioGainToDb(gain / 100f);
    //   sendRxVolume(rx - 1, chan, db);
    // (RxAfGainChanged, TCIServer.cs:1118-1124 [v2.10.3.15]).
    //
    // Mapping: TCI receiver N -> slice id N, the convention documented at
    // TciProtocol::buildInitialRadioStateLines and used by every per-rx shim
    // in RadioModel.cpp.  Both channel slots of the receiver are emitted
    // because Longpath has no sub-receiver model, so one SliceModel::afGain
    // stands in for both -- the same collapse the init burst applies, and the
    // same one Thetis itself applies to RX2 (sendRxVolume(1, 1, rx2vol) reuses
    // rx2vol, TCIServer.cs:2557 [v2.10.3.15], because there is no RX2-sub
    // slider).  Emitting only channel 0 would leave a client's channel-1 slot
    // pinned at whatever the init burst reported.
    //
    // rx_volume uses the LOG curve (audioGainToDb), not the LINEAR curve the
    // master volume: line uses.
    connect(slice, &SliceModel::afGainChanged, this,
            [this, sliceId](int gain) {
                const int linear = qBound(0, gain, 100);
                const double gainDb = tciAudioGainToDb(linear / 100.0);
                const QString gainStr = QString::number(gainDb, 'f', 2);
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rx_volume:%1,0,%2;").arg(sliceId).arg(gainStr));
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rx_volume:%1,1,%2;").arg(sliceId).arg(gainStr));
            });

    // ── APF (Audio Peak Filter) -- rx_apf_enable ───────────────────────────
    // Source: Thetis APFChangedHandlers at TCIServer.cs:6770 [v2.10.3.15]
    // routed to OnApfChanged.  SliceModel exposes apfEnabledChanged directly.
    connect(slice, &SliceModel::apfEnabledChanged, this,
            [this, sliceId](bool on) {
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rx_apf_enable:%1,%2;")
                        .arg(sliceId)
                        .arg(on ? QStringLiteral("true") : QStringLiteral("false")));
            });

    // ── BIN (Binaural) -- rx_bin_enable ────────────────────────────────────
    // Source: Thetis BINChangedHandlers at TCIServer.cs:6762 [v2.10.3.15]
    // routed to OnBinChanged.  SliceModel exposes binauralEnabledChanged.
    connect(slice, &SliceModel::binauralEnabledChanged, this,
            [this, sliceId](bool on) {
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rx_bin_enable:%1,%2;")
                        .arg(sliceId)
                        .arg(on ? QStringLiteral("true") : QStringLiteral("false")));
            });

    // ── DIGL / DIGU click-tune offsets ─────────────────────────────────────
    // Source: Thetis DIGLOffsetChangedHandlers + DIGUOffsetChangedHandlers at
    // TCIServer.cs:6772-6773 [v2.10.3.15].  Thetis treats these as radio-
    // global (DIGLClickTuneOffset / DIGUClickTuneOffset Console properties);
    // Longpath stores per-slice on SliceModel.  Broadcast only the active
    // slice's change to match the init-burst active-slice semantic; per-slice
    // changes on the inactive slice are silently dropped (operator only sees
    // one DIGL value at a time in UI).
    connect(slice, &SliceModel::diglOffsetHzChanged, this,
            [this, slice](int hz) {
                if (m_model && m_model->activeSlice() == slice) {
                    m_protocol->enqueueLocalBroadcast(
                        QStringLiteral("digl_offset:%1;").arg(hz));
                }
            });
    connect(slice, &SliceModel::diguOffsetHzChanged, this,
            [this, slice](int hz) {
                if (m_model && m_model->activeSlice() == slice) {
                    m_protocol->enqueueLocalBroadcast(
                        QStringLiteral("digu_offset:%1;").arg(hz));
                }
            });
}

// ── hookGlobalBroadcasts() ───────────────────────────────────────────────────
//
// Radio-global ChangedHandlers from Thetis TCIServer.cs:6727-6788 [v2.10.3.15]
// that hookSliceBroadcasts doesn't cover.  Each Thetis Console.XxxChangedHandlers
// += OnXxxChanged subscription maps to one Qt connect() here.
//
// Production wiring: TciServer outlives RadioModel inside MainWindow but
// stop() severs every RadioModel -> this connection via the wholesale
// QObject::disconnect(m_model, nullptr, this, nullptr) call.  So this method
// is callable on every start() and resets the m_globalBroadcastsWired flag.

void TciServer::hookGlobalBroadcasts()
{
    if (!m_model || !m_protocol || m_globalBroadcastsWired) {
        return;
    }

    // ── MOX (trx: line) ────────────────────────────────────────────────────
    // Source: Thetis MoxChangeHandlers at TCIServer.cs:6727 [v2.10.3.15]
    // routed to OnMoxChangeHandler -> sendMOX.  MoxController is the
    // authoritative MOX state holder; moxStateChanged fires at the END of
    // the TX/RX walk (Codex P1: TXEnable boundary).  Format from
    // sendMOX at TCIServer.cs:2207-2211 [v2.10.3.13].
    if (auto* mox = m_model->moxController()) {
        // Who keyed the radio (2026-09-17): the moment MOX starts going off
        // — from any source, the client included — nobody owns it, so a
        // later local key-up is never attributed to a client that keyed
        // earlier (its disconnect would otherwise unkey the operator).
        // moxChanging fires synchronously at the START of the TX→RX walk;
        // moxStateChanged only at its END, behind the key-up/PTT-out
        // timers — and an operator who re-keys quickly cancels that chain
        // (stopAllTimers), so the end signal never comes. Hence the start
        // signal here.
        connect(mox, &MoxController::moxChanging, this,
                [this](int, bool, bool newMox) {
                    if (!newMox) {
                        m_moxOwner = nullptr;
                        stopKeyedWatchdog();
                    }
                });
        connect(mox, &MoxController::moxStateChanged, this,
                [this](bool on) {
                    const QString boolStr =
                        on ? QStringLiteral("true") : QStringLiteral("false");
                    // Thetis sendMOX(0, ...) + sendMOX(1, MOX && VFOBTX &&
                    // bRX2Enabled).  Until VFOBTX state plumbing lands the
                    // rx==1 channel is always false (the !VFOBTX path of
                    // sendInitialRadioState matches this).
                    m_protocol->enqueueLocalBroadcast(
                        QStringLiteral("trx:0,%1;").arg(boolStr));
                    m_protocol->enqueueLocalBroadcast(
                        QStringLiteral("trx:1,false;"));
                    // MOX gates rx_enable / tx_enable per Thetis sendRXEnable
                    // / sendTXEnable at TCIServer.cs:2515-2516 + 2618-2619
                    // [v2.10.3.15].  Re-emit both to mirror the init burst
                    // when MOX flips.
                    bool rx2en = false;
                    QMetaObject::invokeMethod(m_model, "rx2Enabled",
                                              Qt::DirectConnection,
                                              Q_RETURN_ARG(bool, rx2en));
                    const QString notMox =
                        on ? QStringLiteral("false") : QStringLiteral("true");
                    m_protocol->enqueueLocalBroadcast(
                        QStringLiteral("rx_enable:0,%1;").arg(notMox));
                    m_protocol->enqueueLocalBroadcast(
                        QStringLiteral("rx_enable:1,%1;")
                            .arg((rx2en && !on) ? QStringLiteral("true")
                                                 : QStringLiteral("false")));
                    m_protocol->enqueueLocalBroadcast(
                        QStringLiteral("tx_enable:0,%1;").arg(notMox));
                    m_protocol->enqueueLocalBroadcast(
                        QStringLiteral("tx_enable:1,%1;")
                            .arg((rx2en && !on) ? QStringLiteral("true")
                                                 : QStringLiteral("false")));
                });
    }

    // ── TUNE (tune: line) ──────────────────────────────────────────────────
    // Source: Thetis TuneChangedHandlers at TCIServer.cs:6737 [v2.10.3.15]
    // routed to OnTuneChanged -> sendTune.  Longpath's TUN state lives on
    // TransmitModel as the m_tune bool + tuneChanged signal (mirrors Thetis
    // chkTUN.Checked at console.cs:18677-18684 [v2.10.3.15]).
    connect(&m_model->transmitModel(), &TransmitModel::tuneChanged, this,
            [this](bool on) {
                const QString boolStr =
                    on ? QStringLiteral("true") : QStringLiteral("false");
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("tune:0,%1;").arg(boolStr));
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("tune:1,false;"));  // !VFOBTX path
            });

    // ── DRIVE + TUNE_DRIVE (drive: / tune_drive: lines) ────────────────────
    // Source: Thetis PowerChangedHandlers at TCIServer.cs:1090-1095
    // [v2.10.3.13] — die Konsole meldet jede Leistungsänderung von sich aus
    // weiter (sendDrivePower / sendTunePower), damit ein Client, der den
    // Regler NICHT bewegt hat, den neuen Stand trotzdem sieht.
    //
    // Ohne das hier hätte eine Fernbedienung ihren Leistungsregler zwar
    // setzen können (handleDriveCommand), aber jedes Drehen am Gerät selbst
    // wäre ihr entgangen — der Schieber am Telefon stünde dann falsch, bis
    // jemand neu abfragt.
    connect(&m_model->transmitModel(), &TransmitModel::powerChanged, this,
            [this](int pct) {
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("drive:0,%1;").arg(std::clamp(pct, 0, 100)));
            });
    // 2026-12-15: gemeldet wird der Bandwert (RadioModel::tuneDrivePower),
    // nicht der globale -- dieselbe Zahl, die der Tune-Regler zeigt.
    const auto tuneMelden = [this]() {
        m_protocol->enqueueLocalBroadcast(QStringLiteral("tune_drive:0,%1;")
            .arg(std::clamp(m_model->tuneDrivePower(), 0, 100)));
    };
    connect(&m_model->transmitModel(), &TransmitModel::tunePowerChanged, this,
            [tuneMelden](int) { tuneMelden(); });
    connect(&m_model->transmitModel(), &TransmitModel::tunePowerByBandChanged, this,
            [tuneMelden](Band, int) { tuneMelden(); });

    // ── TX-Equalizer fuer die App (2026-12-12, Longpath-eigen) ────────────
    // Wie rx_eq_ist: jede Aenderung, auch die am EqApplet, geht an alle.
    {
        const auto txEqMelden = [this]() {
            m_protocol->enqueueLocalBroadcast(txEqIstZeile());
        };
        TransmitModel* tm = &m_model->transmitModel();
        connect(tm, &TransmitModel::txEqEnabledChanged, this, txEqMelden);
        connect(tm, &TransmitModel::txEqPreampChanged, this, txEqMelden);
        connect(tm, &TransmitModel::txEqBandChanged, this, txEqMelden);
    }

    // ── MON enable + volume (mon_enable: / mon_volume: lines) ──────────────
    // Source: Thetis MONChangedHandlers + MONVolumeChangedHandlers at
    // TCIServer.cs:6744-6745 [v2.10.3.15] routed to OnMONChanged /
    // OnMONVolumeChanged.  TransmitModel holds both.
    connect(&m_model->transmitModel(), &TransmitModel::monEnabledChanged, this,
            [this](bool on) {
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("mon_enable:%1;")
                        .arg(on ? QStringLiteral("true")
                                : QStringLiteral("false")));
            });
    connect(&m_model->transmitModel(), &TransmitModel::monitorVolumeChanged, this,
            [this](float volume) {
                // sendMONVolume uses linearToDbVolume(TXAF) where TXAF is the
                // 0..100 linear slider (TCIServer.cs:2655 [v2.10.3.15]).
                // monitorVolume is float [0..1]; scale before passing.
                const int linear =
                    qBound(0, static_cast<int>(volume * 100.0f + 0.5f), 100);
                const double db = tciLinearToDbVolume(linear);
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("mon_volume:%1;")
                        .arg(QString::number(db, 'f', 1)));
            });

    // ── AF volume (volume: line only) ──────────────────────────────────────
    // Source: Thetis VolumeChangedHandlers at TCIServer.cs:6746 [v2.10.3.15]
    // routed to OnVolumeChanged -> sendVolume.  AudioEngine is the live
    // volume holder.
    //
    // rx_volume is deliberately NOT emitted here.  Thetis's OnVolumeChanged
    // (TCIServer.cs:7806-7817 [v2.10.3.15]) calls only sendVolume and never
    // touches rx_volume: the master AF slider is a separate console field
    // from the per-receiver gains.  This handler used to re-broadcast all
    // four rx_volume slots from that one global value, which collapsed Task
    // 10's per-slice init burst (buildInitialRadioStateLines in
    // TciProtocol.cpp) back to a single shared number the moment the operator
    // touched the master slider after connect.  The live per-rx source is a
    // separate event upstream -- console.RXGainChangedHandlers routed to
    // OnRxAfGainChanged (TCIServer.cs:6780 + 7722-7733 [v2.10.3.15]) -- whose
    // Longpath analog is the afGainChanged connect in wireSliceForBroadcast.
    if (auto* audio = m_model->audioEngine()) {
        connect(audio, &AudioEngine::volumeChanged, this,
                [this](float volume) {
                    const int linear =
                        qBound(0, static_cast<int>(volume * 100.0f + 0.5f), 100);
                    // volume: line uses LINEAR curve (linearToDbVolume).
                    const double volDb = tciLinearToDbVolume(linear);
                    m_protocol->enqueueLocalBroadcast(
                        QStringLiteral("volume:%1;")
                            .arg(QString::number(volDb, 'f', 1)));
                });
    }

    // ── HW sample rate (iq_samplerate: + audio_samplerate: implicit) ───────
    // Source: Thetis HWSampleRateChangedHandlers at TCIServer.cs:6739
    // [v2.10.3.15] routed to OnHWSampleRateChanged.  Thetis emits
    // sendIQSampleRate + the IF limits update.  Longpath fires
    // RadioModel::wireSampleRateChanged with a double.
    connect(m_model, &RadioModel::wireSampleRateChanged, this,
            [this](double rateHz) {
                const int rateInt = static_cast<int>(rateHz);
                // Fuer den Spektrum-Ausschnitt festhalten: er muss wissen,
                // wie viele Hertz die Bins zusammen abdecken.
                m_fftSampleRate.store(rateInt, std::memory_order_release);
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("iq_samplerate:%1;").arg(rateInt));
                // sendIFLimits follows in Thetis (TCIServer.cs:2535-2536
                // [v2.10.3.13]).  halfSample = SampleRateRX1 / 2.
                const int halfSample = rateInt / 2;
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("if_limits:%1,%2;")
                        .arg(-halfSample).arg(halfSample));
            });

    // ── Power (start; / stop; line) ────────────────────────────────────────
    // Source: Thetis PowerChangeHanders at TCIServer.cs:6735 [v2.10.3.15]
    // routed to OnPowerChangeHander -> sendStartStop.  Longpath collapses
    // Power-on and connection-up into a single concept; emit start; on
    // connect, stop; on disconnect.  Architectural divergence already
    // documented in RadioModel::powerOn() shim and the buildInitialRadioState
    // start;/stop; emission site.
    connect(m_model, &RadioModel::connectionStateChanged, this,
            [this](Longpath::ConnectionState newState) {
                // Mirror buildInitialRadioStateLines: emit one or the other
                // (never both).  ConnectionState::Connected -> start; any
                // other state -> stop;.  Format from sendStart / sendStop in
                // TCIServer.cs:5786-5792 [v2.10.3.15].
                if (newState == Longpath::ConnectionState::Connected) {
                    m_protocol->enqueueLocalBroadcast(QStringLiteral("start;"));
                } else {
                    m_protocol->enqueueLocalBroadcast(QStringLiteral("stop;"));
                }
            });

    // ── RX2 enabled (rx_enable:1 + rx_channel_enable:1,0 + lock:1) ────────
    // Source: Thetis RX2EnabledChangedHandlers at TCIServer.cs:6741
    // [v2.10.3.15] routed to OnRX2EnabledChanged.  Thetis re-emits the
    // initial state for the rx==1 lines that depend on bRX2Enabled.
    connect(m_model, &RadioModel::activeRxCountChanged, this,
            [this](int newCount) {
                const bool en = (newCount >= 2);
                const QString boolStr =
                    en ? QStringLiteral("true") : QStringLiteral("false");
                bool mox = false;
                QMetaObject::invokeMethod(m_model, "mox",
                                          Qt::DirectConnection,
                                          Q_RETURN_ARG(bool, mox));
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rx_enable:1,%1;")
                        .arg((en && !mox) ? QStringLiteral("true")
                                          : QStringLiteral("false")));
                m_protocol->enqueueLocalBroadcast(
                    QStringLiteral("rx_channel_enable:1,0,%1;").arg(boolStr));
                if (en) {
                    bool lock1 = false;
                    QMetaObject::invokeMethod(m_model, "lock",
                                              Qt::DirectConnection,
                                              Q_RETURN_ARG(bool, lock1),
                                              Q_ARG(int, 1));
                    m_protocol->enqueueLocalBroadcast(
                        QStringLiteral("lock:1,%1;")
                            .arg(lock1 ? QStringLiteral("true")
                                        : QStringLiteral("false")));
                }
            });

    m_globalBroadcastsWired = true;
}

TciServer::~TciServer()
{
    stop();
}

// ── start() ─────────────────────────────────────────────────────────────────
//
// From AetherSDR src/core/TciServer.cpp:159-181 [@0cd4559] — transport pattern.
// Longpath diverges from AetherSDR in two ways:
//   1. Bind address: default QHostAddress::LocalHost, but the
//      bindAddress overload accepts any valid address (Phase 3J-1 closeout
//      Item 1).  The Setup → CAT/Network/TCI bind-interface dropdown
//      writes the operator's choice into AppSettings, and MainWindow
//      resolves it to QHostAddress before calling this overload.
//      Loopback remains the safe default for operators who don't touch
//      the new dropdown.
//   2. double-start contract: return false + log warning (AetherSDR returns
//      m_server->isListening(), treating double-start as idempotent-true).
//      Longpath rejects double-start so the caller can detect misuse early.

// Wie lange bis zum naechsten Versuch. Fuenf Sekunden sind kurz genug, dass
// ein Netzwechsel sich von selbst heilt, bevor jemand zum Telefon greift, und
// lang genug, dass im Log keine Wand entsteht.
static constexpr int kBindWiederversuchMs = 5000;

void TciServer::bindWiederversuchPlanen(const QHostAddress& adresse,
                                        quint16 port, const QString& grund)
{
    m_bindWunschAdresse = adresse;
    m_bindWunschPort = port;
    if (!m_bindWiederversuch) {
        m_bindWiederversuch = new QTimer(this);
        m_bindWiederversuch->setSingleShot(true);
        m_bindWiederversuch->setInterval(kBindWiederversuchMs);
        connect(m_bindWiederversuch, &QTimer::timeout, this, [this]() {
            // Zwischenzeitlich doch gestartet oder abbestellt? Dann nichts tun.
            if (m_server || m_bindWunschPort == 0) { return; }
            start(m_bindWunschAdresse, m_bindWunschPort);
        });
    }
    m_bindWiederversuch->start();
    emit bindWartetAufAdresse(adresse.toString(), port, grund);
}

void TciServer::bindWiederversuchAbbrechen()
{
    if (m_bindWiederversuch) { m_bindWiederversuch->stop(); }
    m_bindWunschPort = 0;
}

bool TciServer::start(quint16 port)
{
    return start(QHostAddress(QHostAddress::LocalHost), port);
}

bool TciServer::start(const QHostAddress& bindAddress, quint16 port)
{
    if (m_server) {
        qCWarning(lcTci) << "TciServer::start called while already listening on port"
                         << m_server->serverPort();
        return false;
    }

    m_server = new QWebSocketServer(
        // Der Servername steht im "Server:"-Kopf des WebSocket-
        // Handshakes. Bis zum 2026-09-17 hiess er "NereusSDR-TCI" und
        // war als Bindung an Gegenstellen gedacht; TCI-Clients (WSJT-X,
        // JTDX, Logger) verbinden aber nur ueber Host:Port und merken
        // sich diesen Kopf nicht. Betreiber: "wir haben kein nereus …
        // weg damit."
        QStringLiteral("Longpath-TCI"),
        QWebSocketServer::NonSecureMode, this);

    // From AetherSDR src/core/TciServer.cpp:168-174 [@0cd4559] — listen + error path.
    // Phase 3J-1 closeout Item 1: bindAddress comes from the operator's
    // Setup choice (default 127.0.0.1).  Any/0.0.0.0 exposes the TCI
    // server to the LAN — there is no authentication in TCI 2.0 — so the
    // Setup UI surfaces a tooltip warning when a non-loopback option is
    // selected.
    if (!m_server->listen(bindAddress, port)) {
        const QString errStr = m_server->errorString();
        // Nicht jede Sekunde dasselbe ins Log schreiben: der erste Fehlschlag
        // und danach einer je Minute reichen, um die Lage zu belegen, ohne
        // die Datei zuzumuellen.
        if (m_bindFehlversuche == 0
            || (m_bindFehlversuche % (60000 / kBindWiederversuchMs)) == 0) {
            qCWarning(lcTci) << "TciServer: failed to listen on"
                             << bindAddress.toString() << "port" << port
                             << errStr
                             << "— Wiederversuch in"
                             << (kBindWiederversuchMs / 1000) << "s"
                             << "(Fehlversuch" << (m_bindFehlversuche + 1) << ")";
        }
        delete m_server;
        m_server = nullptr;
        ++m_bindFehlversuche;
        bindWiederversuchPlanen(bindAddress, port, errStr);
        emit errorOccurred(errStr);
        return false;
    }

    // Geschafft — ein etwa laufender Wiederversuch hat seine Schuldigkeit getan.
    bindWiederversuchAbbrechen();
    if (m_bindFehlversuche > 0) {
        qCInfo(lcTci) << "TciServer: listen auf" << bindAddress.toString()
                      << "port" << port << "nach" << m_bindFehlversuche
                      << "Fehlversuchen doch geglueckt";
        m_bindFehlversuche = 0;
    }

    connect(m_server, &QWebSocketServer::newConnection,
            this, &TciServer::onNewConnection);

    // ── Herkunftsprüfung (2026-09-30) ───────────────────────────────────────
    //
    // WebSocket-Verbindungen unterliegen NICHT der Gleiche-Herkunft-Regel des
    // Browsers. Ohne diesen Haken konnte jede beliebige Webseite, die der
    // Bediener irgendwo im Browser offen hat, `new WebSocket("ws://127.0.0.1:
    // 50001")` aufmachen und `trx:0,true;` schicken — also die Station tasten.
    // Die Bindung an 127.0.0.1 hilft dagegen NICHT: sie hält andere Rechner
    // fern, nicht einen Browser auf genau diesem Rechner. Auch Thetis,
    // deskHPSDR und AetherSDR haben diese Prüfung nicht; sie ist
    // Longpath-eigen.
    //
    // Die Regel, und warum sie nichts kaputtmacht:
    //   - Native Clients (WSJT-X, JTDX, N1MM+, Log4OM, Hamlib, TCI Remote)
    //     senden beim Handschlag KEINEN Origin-Kopf. Sie werden angenommen
    //     wie bisher.
    //   - Ein Browser sendet IMMER einen Origin-Kopf. Solche Verbindungen
    //     werden nur angenommen, wenn die Herkunft in `TciAllowedOrigins`
    //     steht (Vorgabe: leer, also keine).
    //
    // Deshalb ist es ausdrücklich KEINE Erlaubnisliste über alle Clients —
    // das würde jeden Logger aussperren, der nichts von Herkünften weiß —
    // sondern genau eine Sperre gegen fremde Webseiten.
    //
    // Eine eigene Longpath-Weboberfläche trägt sich später hier ein.
    connect(m_server, &QWebSocketServer::originAuthenticationRequired,
            // Kein `this` in der Erfassung: `istEigeneHerkunft` ist eine
            // freie Funktion in dieser Datei. Die Erfassung war ungenutzt
            // und die einzige Warnung, die diese Datei noch erzeugte.
            this, [](QWebSocketCorsAuthenticator* auth) {
                if (!auth) { return; }
                const QString origin = auth->origin().trimmed();
                if (origin.isEmpty()) {
                    auth->setAllowed(true);   // nativer Client, kein Browser
                    return;
                }
                const QStringList allowed =
                    AppSettings::instance()
                        .value(QStringLiteral("TciAllowedOrigins"), QString())
                        .toString()
                        .split(QLatin1Char(','), Qt::SkipEmptyParts);
                bool ok = false;
                for (const QString& a : allowed) {
                    if (a.trimmed().compare(origin, Qt::CaseInsensitive) == 0) {
                        ok = true;
                        break;
                    }
                }
                // Die EIGENE Weboberfläche gilt ohne Eintrag.
                //
                // Hier stand seit dem Bau der Prüfung: "Eine eigene
                // Longpath-Weboberfläche trägt sich später hier ein." Sie kam
                // (die Handfunke), nur eingetragen hat sie sich nie — und am
                // 2026-10-01 stand der Operator eine Stunde vor einer Seite,
                // die nur "keine Antwort" meldete, während Longpath jede
                // Verbindung still mit 403 abwies. Eine Liste, die von Hand
                // gepflegt werden muss, damit das eigene Programm mit sich
                // selbst reden darf, ist keine Sicherheit, sondern eine Falle.
                //
                // Erlaubt ist darum eine Herkunft, die auf DIESEN Rechner
                // zeigt. Das gibt nichts preis: eine fremde Webseite liegt
                // immer auf einer fremden Herkunft, und genau die bleibt
                // draußen. Wogegen die Prüfung gebaut wurde — die
                // beliebige Seite im Browser des Operators, die heimlich
                // `trx:0,true;` schickt —, davor schützt sie unverändert.
                if (!ok) { ok = istEigeneHerkunft(origin); }
                auth->setAllowed(ok);
                if (!ok) {
                    qCWarning(lcTci)
                        << "TciServer: Verbindung aus dem Browser abgelehnt,"
                        << "Herkunft" << origin
                        << "— weder dieser Rechner noch in TciAllowedOrigins";
                }
            });

    // Sendezeit-Deckel aus den Einstellungen übernehmen (0 = aus, Vorgabe
    // 180 s). Beim Start gelesen statt bei jedem Tasten, damit eine Änderung
    // während eines laufenden Sendevorgangs nicht mitten hinein greift; der
    // Setter oben zieht sie für den nächsten Start ohnehin nach.
    setTxTimeCapSeconds(AppSettings::instance()
                            .value(QStringLiteral("TciMaxTransmitSeconds"), 180)
                            .toInt());

    qCInfo(lcTci) << "TciServer: listening on" << m_server->serverPort()
                  << "| Sendezeit-Deckel" << m_txTimeCapSeconds << "s";
    emit serverStarted(m_server->serverPort());

    // From Thetis TCIServer.cs:2650-2654 [v2.10.3.13] — 20s server-driven ping
    // with payload "Thetis", per RFC 6455 keepalive semantics.
    // Thetis: "per websock spec ping frames are every 20 seconds. Ideally we
    // should receive something back within 20 seconds, but just use it to cause
    // exception on socket if client has dc'ed without telling us with a
    // disconnect frame."
    // Detects dead clients via Qt's automatic close-on-write-error path.
    m_pingTimer->start(m_pingIntervalMs);

    // Phase 14: start the outbound drain timer (stops again in stop()).
    m_drainTimer->start();

    // Phase 19: start sensor broadcast timers.
    // From Thetis: RxSensorsTimerCallback / TxSensorsTimerCallback are started
    // by setRxSensorsEnabled / setTxSensorsEnabled per-listener
    // (TCIServer.cs:2566, 2581 [v2.10.3.13]).  Longpath uses server-wide
    // timers that check per-client rxSensorsEnabled / txSensorsEnabled flags
    // on each tick — simpler with the Qt architecture.
    m_rxSensorTimer->start();
    m_txSensorTimer->start();

    // Phase 3J-1 review P2.3: reconnect DSP audio tap + IQ tap after a
    // stop() → start() cycle.  stop() severs these connections; hookAudioAndIqTaps
    // re-establishes them idempotently (no-op on the first start() call, since
    // the constructor already called hookAudioAndIqTaps).
    hookAudioAndIqTaps();

    // Review P2 #5 fix (2026-05-22): re-hook slice broadcasts on every start().
    // stop()'s QObject::disconnect(m_model, nullptr, this, nullptr) severs ALL
    // RadioModel -> TciServer connections, including the sliceAdded subscriber
    // wired by hookSliceBroadcasts.  Without re-hooking, slices added between
    // a stop()/start() cycle never get broadcast wiring (operator tunes after
    // server restart go un-broadcast).  hookSliceBroadcasts is idempotent --
    // it skips slices already in m_broadcastWiredSlices and the new
    // sliceAdded connect is a fresh wire each call.  Same reasoning applies
    // to hookGlobalBroadcasts (MOX, TUN, MON, AF volume, sample rate, etc.).
    hookSliceBroadcasts();
    hookGlobalBroadcasts();

    return true;
}

// ── stop() ───────────────────────────────────────────────────────────────────
//
// From AetherSDR src/core/TciServer.cpp:184-207 [@0cd4559] — disconnect-and-
// cleanup loop pattern.  Longpath uses QHash iteration instead of QList.

void TciServer::stop()
{
    // Ein ausdrueckliches Beenden hebt auch einen laufenden Wiederversuch auf
    // — und zwar VOR dem Ausstieg unten: nach einem gescheiterten listen() ist
    // `m_server` null, der Wiederversuch laeuft aber trotzdem. Stuende das
    // Abbrechen danach, liefe er nach einem stop() munter weiter und holte den
    // Server hinter dem Ruecken des Bedieners wieder hoch.
    // Hat ein Bind gewartet, muss das Ausschalten nach aussen dringen --
    // sonst bleibt der Grund stehen, den `bindWartetAufAdresse` gemeldet hat.
    // Gefunden am 2026-10-31: `m_server` ist nach einem gescheiterten
    // listen() null, also nahm stop() unten den frueheren Ausstieg und
    // emittierte NICHTS. Die Setup-Seite zeigte danach weiter „wartet auf
    // ...", obwohl der Betreiber den Server selbst abgeschaltet hatte, und
    // dem Applet fehlte dieselbe Kante.
    const bool bindHatGewartet = (m_bindFehlversuche > 0);
    bindWiederversuchAbbrechen();
    m_bindFehlversuche = 0;

    if (!m_server) {
        if (bindHatGewartet) { emit serverStopped(); }
        return;
    }

    // Phase 26 review finding #4: explicitly sever DSP-thread signal connections
    // BEFORE stopping timers and clearing client state.  The audio tap from
    // RxChannel::audioFrameReady uses Qt::DirectConnection, meaning the slot
    // runs on the DSP thread.  If the DSP thread emits after we clear m_clients
    // (below) but before TciServer's vtable is gone, the slot accesses freed
    // memory.  Disconnecting here closes that window.
    //
    // RadioModel::rawIqData uses Qt::QueuedConnection so its slot is marshalled
    // to the main thread and cannot race with destruction, but we disconnect it
    // here for symmetry and safety.
    //
    // Phase 3J-1 review P2.3: reset guard flags so hookAudioAndIqTaps() re-arms
    // on the next start() call.
    if (m_model) {
        QObject::disconnect(m_model, nullptr, this, nullptr);
        m_iqTapConnected = false;  // P2.3: reset so start() can reconnect
        // Review P2 #5 fix (2026-05-22): the wholesale disconnect above
        // severs hookGlobalBroadcasts' MOX / TUN / MON / volume / sample-rate
        // / connection-state subscribers (all rooted on m_model and its
        // sub-models).  Reset the guard so start() re-arms them.
        m_globalBroadcastsWired = false;
    }
    // 2026-05-17 crash fix: m_audioTapSources is now QSet<QPointer<RxChannel>>
    // (see TciServer.h).  Skip entries whose underlying RxChannel was
    // already destroyed (typical after a disconnect-from-radio that ran
    // m_wdspEngine->shutdown()).  Qt::~QObject already auto-disconnected
    // those signals when the channel died, so the missed iteration is a
    // no-op rather than missed cleanup.
    for (const QPointer<RxChannel>& rxCh : std::as_const(m_audioTapSources)) {
        if (rxCh) {
            QObject::disconnect(rxCh.data(), nullptr, this, nullptr);
        }
    }
    m_audioTapSources.clear();  // P2.3: reset so hookAudioAndIqTaps() re-arms

    m_pingTimer->stop();
    stopKeyedWatchdog();
    m_moxOwner = nullptr;
    m_drainTimer->stop();        // Phase 14: stop drain before disconnecting clients
    m_rxSensorTimer->stop();     // Phase 19: stop sensor broadcast timers
    m_txSensorTimer->stop();

    // Phase 17: release TX audio mutex — no client is active after stop().
    m_txAudioActiveClient = nullptr;

    // Disconnect all connected clients.  We disconnect the socket's signals
    // from this object first to prevent onClientDisconnected() re-entry during
    // the explicit close() calls.
    //
    // Phase 16 Task 16.3 (sub-commit b): destroy all RESAMPLEF instances for
    // each session before clearing the client table. cleanupResamplers is called
    // here so resamplers are destroyed even if QWebSocket::disconnected never
    // fires (e.g. on forceful server shutdown).
    for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
        cleanupResamplers(it.value());
        QWebSocket* ws = it.key();
        ws->disconnect(this);
        ws->close();
        ws->deleteLater();
    }
    m_clients.clear();

    m_server->close();
    delete m_server;
    m_server = nullptr;

    qCInfo(lcTci) << "TciServer: stopped";
    emit serverStopped();
}

// ── isRunning() / port() ─────────────────────────────────────────────────────
//
// From AetherSDR src/core/TciServer.cpp:209-217 [@0cd4559]

bool TciServer::isRunning() const
{
    return m_server && m_server->isListening();
}

quint16 TciServer::port() const
{
    return m_server ? m_server->serverPort() : 0;
}

// ── onNewConnection() ────────────────────────────────────────────────────────
//
// From AetherSDR src/core/TciServer.cpp:247-273 [@0cd4559] — accept-loop
// pattern adapted to the QHash<QWebSocket*, shared_ptr<TciClientSession>> table.

void TciServer::onNewConnection()
{
    while (m_server->hasPendingConnections()) {
        auto* ws = m_server->nextPendingConnection();

        // Phase 26 review finding #7: bound incoming binary (and text) frame
        // size against hostile or malformed frames from a misbehaving local
        // client.  Legitimate TCI audio is ≤ 2048 samples × 2 ch × 4 bytes =
        // 16 KiB + 64-byte header.  2 MiB gives 128× headroom while preventing
        // pathological heap allocations from oversized frames.
        //
        // QWebSocket::setMaxAllowedIncomingMessageSize is per-socket;
        // QWebSocketServer has no equivalent in this Qt6 version.
        //
        // Longpath-original (Thetis hand-rolls RFC 6455 framing with no cap;
        // we're 127.0.0.1-only but a misbehaving local process can still send).
        static constexpr quint64 kMaxIncomingMessageBytes = 2u * 1024u * 1024u;  // 2 MiB
        ws->setMaxAllowedIncomingMessageSize(kMaxIncomingMessageBytes);

        auto session = std::make_shared<TciClientSession>();
        session->socket = ws;
        session->peer   = ws->peerAddress().toString()
                        + QStringLiteral(":")
                        + QString::number(ws->peerPort());
        // TODO Phase 4: extract userAgent from QWebSocket request header
        // (ws->request() is available after the WebSocket handshake; the
        // User-Agent HTTP header maps to session->userAgent).
        session->connectedAt.start();

        // ── Herkunft feststellen (2026-09-30) ────────────────────────────────
        //
        // Begründung an TciClientSession::fromLoopback. Kurz: der Schnitt
        // läuft entlang der Herkunft, nicht entlang eines globalen Schalters.
        // Loopback bleibt, wie es war — jeder Logger und jedes Digimode-
        // Programm verbindet dort und kennt kein auth:. Aus dem Netz muss sich
        // ein Client anmelden.
        //
        // isLoopback() erkennt 127.0.0.0/8 und ::1 zuverlässig; die Adresse
        // kommt vom Socket, nicht vom Client, also ist sie nicht zu fälschen.
        session->fromLoopback = !m_alleAlsNetzFuerTest && ws->peerAddress().isLoopback();

        // ── Die Bruecke sagt, fuer wen sie kommt (2026-10-07) ────────────────
        //
        // Begruendung an TciClientSession::ueberBruecke. Kurz: die Bruecke
        // baut eine eigene Verbindung nach 127.0.0.1 auf, und damit kam
        // jeder Client der App aus Loopback -- an allen drei Freigaben
        // vorbei. Mit diesem Kopfeintrag muss er sich an sie halten.
        //
        // Der Eintrag kann nur NEHMEN. `fromLoopback`, der Handschlag und
        // das Token bleiben unberuehrt; nur `giltAlsNetz()` sagt danach
        // "ja". Wer ihn selbst setzt, verliert also Rechte, statt welche zu
        // bekommen -- deshalb braucht er keine Pruefung, wer ihn gesetzt hat.
        const QByteArray weiterFuer =
            ws->request().rawHeader("X-Longpath-Weitergeleitet");
        if (!weiterFuer.isEmpty()) {
            session->ueberBruecke = true;
            // Die echte Gegenstelle mitschreiben: ohne das steht in jeder
            // Protokollzeile 127.0.0.1, und man sieht nicht, welches Geraet
            // im Heimnetz es war.
            session->peer += QStringLiteral(" (Bruecke fuer %1)")
                                 .arg(QString::fromUtf8(weiterFuer).left(64));
            qCInfo(lcTci) << "TciServer: Verbindung ueber die Bruecke —"
                          << session->peer
                          << "— die Freigaben gelten wie aus dem Netz";
        }

        if (!session->fromLoopback) {
            const QString token = remoteToken();
            // Ohne hinterlegtes Token gibt es keinen Fernzugriff. Das ist die
            // sichere Richtung: lieber niemanden hereinlassen als jeden.
            session->authenticated = false;
            if (token.isEmpty()) {
                qCWarning(lcTci)
                    << "TciServer: Verbindung aus dem Netz von" << session->peer
                    << "abgewiesen — kein Token hinterlegt (Setup → TCI Server)";
                ws->close(QWebSocketProtocol::CloseCodePolicyViolated,
                          QStringLiteral("kein Token hinterlegt"));
                // Der Socket landet hier NICHT in m_clients, also raeumt ihn
                // auch onClientDisconnected() nie weg — er bliebe fuer immer
                // stehen. Ohne diese Zeile laesst jeder Verbindungsversuch
                // einen QWebSocket zurueck, unbegrenzt und ohne jede
                // Anmeldung ausloesbar (Durchsicht 2026-09-30).
                ws->deleteLater();
                continue;
            }
            // Gesperrte Gegenstelle gar nicht erst annehmen. Begruendung an
            // m_fehlversuche: der Kopplungscode ist kurz genug zum Abtippen,
            // also muss das Durchprobieren hier scheitern und nicht an seiner
            // Laenge.
            if (istGesperrt(session->peer)) {
                qCWarning(lcTci) << "TciServer: Verbindung von" << session->peer
                                 << "abgewiesen — zu viele falsche"
                                 << "Kopplungscodes, vorerst gesperrt";
                ws->close(QWebSocketProtocol::CloseCodePolicyViolated,
                          QStringLiteral("zu viele Fehlversuche"));
                ws->deleteLater();
                continue;
            }
            qCInfo(lcTci) << "TciServer: Verbindung aus dem Netz von" << session->peer
                          << "— wartet auf auth:";
        }

        // Phase 26 review finding #3: apply AudioTciPage AppSettings defaults
        // at connect time so that a client that never sends explicit audio
        // config commands inherits the operator's configured preferences.
        //
        // Each key can still be overridden by the client sending an explicit
        // audio_samplerate:N; / audio_stream_* command (Finding #1 interceptor
        // runs after this and wins).
        //
        // TciSliceA_OutputSampleRate / TciSliceB_OutputSampleRate: per-slice
        // defaults.  Phase 3J-1 serves only rx=0 (Slice A), so apply Slice A
        // rate regardless of which slice the client ultimately requests.
        // Slice B rate applied when the session subscribes to rx=1 (Phase 3F+).
        //
        // TciAudioStreamSampleType: stored as "Int16"/"Int24"/"Int32"/"Float32"
        // (capitalised, per AudioTciPage combo items); convert to the int enum
        // matching TciBinaryFrame header format (0=int16, 1=int24, 2=int32, 3=float32).
        //
        // TciAudioStreamSamples: shared key with CatTciServerPage; range [100..2048].
        //
        // TciTxStreamBufferingMs: TX-side buffering; stored in the session for
        // future TxChannel feed latency tuning.  No TciClientSession field for
        // TX buffering yet — documented here for Phase 3J-2 wiring.
        {
            auto& s = AppSettings::instance();

            // Slice A output sample rate.
            // Phase 3J-1 review P1.2: clamp persisted rate to [8000, 384000]
            // (same bounds as the runtime audio_samplerate: interceptor) so a
            // manually-edited settings file cannot inject an out-of-range value
            // that overflows the drain-path resampler output buffer.
            constexpr int kMinAudioSampleRateSettings = 8000;
            constexpr int kMaxAudioSampleRateSettings = 384000;
            const int sliceARateSaved = s.value(
                QStringLiteral("TciSliceA_OutputSampleRate"),
                QStringLiteral("48000")).toString().toInt();
            if (sliceARateSaved >= kMinAudioSampleRateSettings
                    && sliceARateSaved <= kMaxAudioSampleRateSettings) {
                session->audioSampleRate = sliceARateSaved;
            }

            // Audio stream sample type.
            const QString typeSaved = s.value(
                QStringLiteral("TciAudioStreamSampleType"),
                QStringLiteral("Float32")).toString().toLower();
            if (typeSaved == QStringLiteral("int16"))       { session->audioSampleType = 0; }
            else if (typeSaved == QStringLiteral("int24"))  { session->audioSampleType = 1; }
            else if (typeSaved == QStringLiteral("int32"))  { session->audioSampleType = 2; }
            else                                             { session->audioSampleType = 3; }  // float32 default

            // Audio stream block size.
            const int samplesSaved = s.value(
                QStringLiteral("TciAudioStreamSamples"), 2048).toInt();
            if (samplesSaved >= 100 && samplesSaved <= 2048) {
                session->audioStreamSamples = samplesSaved;
            }

            // TciTxStreamBufferingMs — no TciClientSession field yet; log only.
            // TODO Phase 3J-2: add txStreamBufferingMs to TciClientSession and
            // wire into the TX audio drain path so the operator-configured
            // pre-buffer is honored.
            (void)s.value(QStringLiteral("TciTxStreamBufferingMs"), 50).toInt();
        }

        m_clients.insert(ws, session);

        connect(ws, &QWebSocket::textMessageReceived,
                this, &TciServer::onTextMessageReceived);
        connect(ws, &QWebSocket::binaryMessageReceived,
                this, &TciServer::onBinaryMessageReceived);
        connect(ws, &QWebSocket::disconnected,
                this, &TciServer::onClientDisconnected);
        // Keyed-client watchdog (2026-09-17): every client answers pings
        // at the WebSocket layer; only the MOX owner's answers are counted.
        connect(ws, &QWebSocket::pong, this, &TciServer::onPong);

        qCInfo(lcTci) << "TciServer: client connected from" << session->peer;
        emit clientConnected(ws);

        // From Thetis TCIServer.cs:2713 [v2.10.3.13] — sendInitialisationData()
        // is called immediately after upgradeToWebSocket() completes. Without
        // this, real TCI clients (N1MM Logger+, Log4OM, RUMlog-TCI, ESDR3) see
        // a silent connection and either stay in a "waiting" state or close.
        // Bench-discovered 2026-05-10 against websocat — Phase 2 Task 2.1
        // wired the session lifecycle but never invoked buildInitBurst()
        // (Phase 4 Task 4.1+4.2 built the burst but no commit wired it to
        // the connect path).
        // Der Init-Burst geht erst nach der Anmeldung raus. Er verrät sonst
        // Rufzeichen, Gerätetyp, Frequenz und Betriebsart an jeden, der den
        // Port findet — noch bevor irgendetwas geprüft wurde. Auf Loopback ist
        // `authenticated` von vornherein true, dort ändert sich nichts.
        if (m_protocol && session->authenticated) {
            const QStringList burst = m_protocol->buildInitBurst();
            for (const QString& line : burst) {
                session->sendQueue.push(TciSendQueue::Priority::Control, line);
            }
        }
    }
}

// ── onClientDisconnected() ───────────────────────────────────────────────────
//
// From AetherSDR src/core/TciServer.cpp:275+ [@0cd4559] — sender()-based
// lookup pattern, adapted from QList linear search to QHash O(1) lookup.

void TciServer::onClientDisconnected()
{
    auto* ws = qobject_cast<QWebSocket*>(sender());
    if (!ws) { return; }

    auto it = m_clients.find(ws);
    if (it == m_clients.end()) { return; }

    qCInfo(lcTci) << "TciServer: client disconnected from" << it.value()->peer;
    emit clientDisconnected(ws);

    // Ein halber ADIF-Import oder SOTA-Abgleich dieser Sitzung verfaellt mit
    // ihr (2026-12-14) -- sonst blockiert er nach einem WLAN-Abriss zehn
    // Minuten lang, und der rohe Zeiger koennte auf eine neue Sitzung passen.
    if (m_logImport.von == it.value().get()) { m_logImport = LogImport{}; }
    if (m_logSota.von == it.value().get()) { m_logSota = LogSota{}; }

    // Who keyed the radio (2026-09-17): a client that keyed the radio and
    // then vanished — WSJT-X crashed mid-over, a remote client lost its
    // link — must not leave the transmitter keyed until the operator
    // notices. Thetis has this gap (ClientDisconnectedHandler only refreshes
    // stream state); other station servers close it with a transmit lease
    // and a heartbeat. This is the smallest version of that rule: if the
    // socket that last sent trx:N,true is the one going away and MOX is
    // still on, unkey. Only ever unkeys — it can never key.
    if (!m_moxOwner.isNull() && m_moxOwner.data() == ws) {
        releaseMoxHeldBy(ws, it.value()->peer, QStringLiteral("disconnected"));
    }

    // Phase 17: release TX audio mutex if this client held it.
    // QPointer auto-nulls when the socket is deleted (ws->deleteLater below),
    // but we clear explicitly here so activeTxClientCount() returns 0 in the
    // same event-loop pass as the disconnect.
    if (!m_txAudioActiveClient.isNull() && m_txAudioActiveClient.data() == ws) {
        m_txAudioActiveClient = nullptr;
        qCInfo(lcTci) << "TciServer: TX audio mutex released on disconnect";
        // Phase 23: notify indicator / MainWindow.
        emit txAudioActiveClientChanged(nullptr);
        // Phase 3J-1 bench fix: stop TX_CHRONO frames on client disconnect.
        stopTxChrono();
    }

    // Phase 16 Task 16.3 (sub-commit b): destroy all RESAMPLEF instances for
    // this client before removing the session from the map.
    cleanupResamplers(it.value());

    m_clients.erase(it);
    ws->deleteLater();
}

// ── Keyed-client watchdog + shared MOX release (2026-09-17) ──────────────────
//
// Two ways a keying client can go missing: its socket closes (a crash —
// onClientDisconnected handles that) or its event loop freezes while the
// socket stays open (a hang — nothing would ever fire). The watchdog covers
// the second: while a client owns MOX it is pinged every
// m_keyedWatchdogIntervalMs, and after m_keyedWatchdogMaxUnanswered pings
// in a row without a pong, MOX is released exactly as on a disconnect. The
// socket itself is left alone — a client that wakes up again may carry on;
// it just is not allowed to hold the transmitter while nobody is home.

void TciServer::releaseMoxHeldBy(QWebSocket* ws, const QString& peer, const QString& why)
{
    if (m_moxOwner.data() != ws) { return; }
    m_moxOwner = nullptr;
    m_ownerPingsUnanswered = 0;
    stopKeyedWatchdog();
    // Without a model (test path) there is nothing to unkey; the signal
    // still reports that the bookkeeping fired.
    // Der Abstimmträger ist eigens zu nehmen (2026-09-30). `m_isTuning` ist
    // gelatcht und wird von setMox(false) NICHT gelöscht — es fällt nur durch
    // ein ausdrückliches tune-off, den Trennungs-Reset oder completeTuneOff().
    // Ohne diese Zeilen bliebe ein vom Netz getasteter Träger stehen, obwohl
    // der Wachhund gerade festgestellt hat, dass niemand mehr zusieht.
    const bool nochAmTunen = m_model.isNull() ? false : m_model->isTune();
    const bool stillKeyed  = m_model.isNull() ? true  : m_model->mox();
    if (!stillKeyed && !nochAmTunen) { return; }
    qCWarning(lcTci) << "TciServer: client" << peer << "keyed the radio and"
                     << why << "— releasing MOX"
                     << (nochAmTunen ? "und Abstimmträger" : "");
    if (!m_model.isNull()) {
        if (nochAmTunen) { m_model->setTune(false); }
        m_model->setMox(false);
    }
    emit moxReleasedOnClientLoss(peer);
}

// ── Fernzugriff: Token und Sendefreigabe (2026-09-30) ───────────────────────
//
// Begründung an TciClientSession::fromLoopback: der Schnitt läuft entlang der
// Herkunft. Loopback bleibt unangetastet, damit jeder Logger und jedes
// Digimode-Programm weiterläuft; aus dem Netz braucht es Token und eine
// ausdrückliche Sendefreigabe.

namespace {
// Schlüsselbund-Kennung. "Longpath: …" ist die Form, die das Programm überall
// benutzt (siehe CLAUDE.md — der alte Nereus-Name wird nur noch beim Lesen
// erkannt, nie neu geschrieben).
const char* kTokenKey     = "Longpath: TCI Fernzugriff";
const char* kTokenAccount = "tci-remote";
}  // namespace

// ── Rückfall auf die Einstellungsdatei (2026-09-30) ─────────────────────────
//
// Der Schlüsselbund ist der erste Weg und bleibt es. Aber er ist nicht
// überall da:
//
//   * Auf Linux und Windows gibt CredentialStore::store() schlicht `false`
//     zurück (CredentialStore.cpp, #else-Zweig) — dort liess sich bis heute
//     ÜBERHAUPT KEIN Token setzen, und der ganze Fernzugriff war unbenutzbar.
//     Die Setup-Seite nahm die Eingabe entgegen und verwarf sie stillschweigend.
//   * Auf macOS bindet der Schlüsselbund einen Eintrag an die Zugriffsliste
//     des anlegenden Programms. Am 2026-09-30 live erlebt: ein von aussen
//     gesetzter Eintrag war für Longpath nicht lesbar, der Server meldete
//     unverdrossen "kein Token hinterlegt", und von aussen war nicht zu sehen,
//     warum.
//
// Der Rückfall legt das Token im Klartext in die Einstellungsdatei. Das ist
// schwächer als der Schlüsselbund, und deshalb steht es auch so im Log. Es
// ist aber deutlich besser als die Lage davor: ohne Token weist der Server
// JEDE Verbindung aus dem Netz ab, der Fernzugriff ist also nicht etwa
// unsicher, sondern gar nicht vorhanden. Wer sein Telefon ans eigene Funkgerät
// lassen will, braucht einen Weg, der auf seinem Rechner funktioniert.
//
// Wer es sicherer will, hat weiterhin den Schlüsselbund — er wird zuerst
// gefragt, und solange er etwas liefert, wird die Datei nicht angefasst.
namespace {
const char* kTokenSetting = "TciRemoteTokenPlain";
}

bool TciServer::istGesperrt(const QString& peer) const
{
    const auto it = m_fehlversuche.constFind(peer);
    if (it == m_fehlversuche.constEnd()) { return false; }
    if (it->first < kMaxFehl) { return false; }
    const qint64 seit = QDateTime::currentMSecsSinceEpoch() - it->second;
    return seit < kSperreMs;
}

void TciServer::merkeFehlversuch(const QString& peer)
{
    auto& e = m_fehlversuche[peer];
    const qint64 jetzt = QDateTime::currentMSecsSinceEpoch();
    // Nach Ablauf der Sperre von vorn zaehlen — sonst saesse jemand, der
    // sich einmal vertippt hat, fuer immer in der Liste.
    if (e.first >= kMaxFehl
        && (jetzt - e.second) >= kSperreMs) { e.first = 0; }
    e.first += 1;
    e.second = jetzt;
    if (e.first >= kMaxFehl) {
        qCWarning(lcTci) << "TciServer:" << peer << "hat" << e.first
                         << "mal den falschen Kopplungscode geschickt —"
                         << "gesperrt fuer" << (kSperreMs / 60000) << "Minuten";
    }
}

QString TciServer::remoteToken()
{
    const QString ausBund = CredentialStore::retrieve(
        QString::fromLatin1(kTokenKey), QString::fromLatin1(kTokenAccount));
    if (!ausBund.isEmpty()) { return ausBund; }

    return AppSettings::instance()
        .value(QString::fromLatin1(kTokenSetting), QString()).toString();
}

bool TciServer::setRemoteToken(const QString& token)
{
    if (token.isEmpty()) {
        // Die Klartextkopie nur anfassen, wenn es wirklich eine gibt.
        //
        // Ein bedingungsloses setValue() schreibt die Einstellungsdatei bei
        // JEDEM Aufraeumen neu — und im Testbetrieb teilen sich alle
        // Pruefstaende eine Datei (QStandardPaths::setTestModeEnabled).
        // Zwei parallel laufende Staende schrieben sich dann gegenseitig
        // hinein; am 2026-10-01 fiel darueber
        // tst_tci_remote_auth::loopback_bekommt_den_init_burst_ohne_anmeldung
        // im Sammellauf, waehrend er einzeln gruen blieb.
        if (!AppSettings::instance()
                 .value(QString::fromLatin1(kTokenSetting), QString())
                 .toString().isEmpty()) {
            AppSettings::instance().setValue(QString::fromLatin1(kTokenSetting),
                                             QString());
        }
        return CredentialStore::erase(QString::fromLatin1(kTokenKey),
                                      QString::fromLatin1(kTokenAccount));
    }

    if (CredentialStore::store(QString::fromLatin1(kTokenKey),
                               QString::fromLatin1(kTokenAccount), token)) {
        // Geglückt: eine etwaige Klartextkopie aus einem früheren Rückfall
        // gehört jetzt weg, sonst veraltet sie unbemerkt. Auch hier nur
        // anfassen, wenn es eine gibt — Begründung oben.
        if (!AppSettings::instance()
                 .value(QString::fromLatin1(kTokenSetting), QString())
                 .toString().isEmpty()) {
            AppSettings::instance().setValue(QString::fromLatin1(kTokenSetting),
                                             QString());
        }
        return true;
    }

    qCWarning(lcTci) << "TciServer: Der Schlüsselbund nimmt das Token nicht an"
                     << "— es wird im Klartext in den Einstellungen abgelegt."
                     << "Auf Linux und Windows ist das der Normalfall.";
    AppSettings::instance().setValue(QString::fromLatin1(kTokenSetting), token);
    return true;
}

// ── Der Kopplungscode (2026-10-01) ──────────────────────────────────────────
//
// Acht Zeichen, in zwei Vierergruppen gezeigt: ABCD-EFGH.
//
// Vorher waren es 32. Das war aus Sicht der Kryptographie schoener und in
// der Praxis unbrauchbar: niemand tippt 32 Zeichen auf einem Telefon ab,
// ohne sich zu vertippen, und der Betreiber hat genau das zu Recht
// reklamiert.
//
// Warum acht trotzdem reichen: 32^8 sind rund 1,1 Billionen Moeglichkeiten,
// und — das ist der eigentliche Schutz — der Server zaehlt Fehlversuche je
// Gegenstelle und sperrt sie. Durchprobieren scheitert nicht an der Laenge
// des Codes, sondern daran, dass man es nicht oft genug versuchen darf. Ein
// langer Code ohne Versuchsgrenze waere die schlechtere Wahl gewesen.
//
// Base32 ohne 0/O/1/I: wer abtippt, soll nicht ueber eine Null gegen ein O
// stolpern.
QString TciServer::generateRemoteToken()
{
    static const char kAlpha[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";  // 32 Zeichen
    QString out;
    out.reserve(9);
    for (int i = 0; i < 8; ++i) {
        if (i == 4) { out.append(QLatin1Char('-')); }
        out.append(QLatin1Char(kAlpha[QRandomGenerator::system()->bounded(32)]));
    }
    return out;
}

// Vergleichsform: Bindestriche weg, Kleinschreibung hoch. Wer den Code
// abtippt, soll ihn schreiben duerfen, wie er ihn liest — mit oder ohne
// Strich, gross oder klein.
QString TciServer::normalisierterCode(const QString& roh)
{
    QString s;
    s.reserve(roh.size());
    for (QChar c : roh) {
        if (c == QLatin1Char('-') || c.isSpace()) { continue; }
        s.append(c.toUpper());
    }
    return s;
}

bool TciServer::remoteLogAllowed()
{
    // Ab Werk JA -- anders als beim Senden, weil hier nichts abstrahlt. Wer
    // das Loggen aus dem Netz nicht will, schaltet es ab; das Token gilt
    // ohnehin.
    return AppSettings::instance()
               .value(QStringLiteral("TciAllowRemoteLog"), QStringLiteral("True"))
               .toString() != QStringLiteral("False");
}

namespace {

// Gilt diese Sitzung als „aus dem Netz"?
//
// Zwei Wege fuehren hierher, und beide sollen dieselben Freigaben
// durchlaufen:
//
//   * eine echte Verbindung aus dem Netz (`!fromLoopback`), und
//   * eine, die ueber `handfunke/tci-bruecke.py` hereinkam. Die Bruecke
//     baut eine EIGENE Verbindung nach 127.0.0.1 auf, also kommt das
//     Telefon fuer Longpath aus Loopback -- und Loopback ist hier das
//     Vertrauen selbst. Genau der Fall, fuer den die Freigaben gebaut
//     wurden, lief bis zum 2026-10-07 an ihnen vorbei.
//
// Diese Funktion kann nur NEHMEN: sie gibt true zurueck, wo vorher
// `!fromLoopback` stand, und true heisst „Freigabe noetig". Am
// Handschlag und am Token aendert sie nichts.
bool giltAlsNetz(const TciClientSession& s)
{
    return !s.fromLoopback || s.ueberBruecke;
}

}  // namespace

bool TciServer::remoteRotorAllowed()
{
    // Ab Werk NEIN -- wie beim Senden, und aus demselben Grund: am anderen
    // Ende haengt echtes Metall. Ein Rotor strahlt zwar nicht, aber er
    // dreht einen Mast, an dem Kabel haengen, und er tut es minutenlang
    // ohne Zutun. Wer das aus dem Netz will, schaltet es bewusst frei.
    return AppSettings::instance()
               .value(QStringLiteral("TciAllowRemoteRotor"), QStringLiteral("False"))
               .toString() == QStringLiteral("True");
}

bool TciServer::remoteTxAllowed()
{
    // Ab Werk NEIN. Wer aus dem Netz senden will, schaltet es bewusst frei —
    // und hat dann immer noch Token, Sendezeit-Deckel und Wachhund über sich.
    return AppSettings::instance()
               .value(QStringLiteral("TciAllowRemoteTx"), QStringLiteral("False"))
               .toString() == QStringLiteral("True");
}

// ── Sendezeit-Deckel (2026-09-30) ───────────────────────────────────────────
//
// Begründung am Feld m_txTimeCap in TciServer.h. Kurz: der Wachhund oben
// fängt einen toten oder eingefrorenen Client; er fängt nicht den Client, der
// putzmunter weitersendet, weil das Telefon in der Tasche liegt. Dagegen
// hilft nur eine harte Obergrenze je Sendevorgang.
//
// Bewusst NICHT an MOX allgemein gehängt, sondern an den TCI-MOX-Besitzer:
// wer vor dem Gerät sitzt und selbst tastet, sieht ja, dass er sendet.

void TciServer::setTxTimeCapSeconds(int seconds)
{
    m_txTimeCapSeconds = qMax(0, seconds);
    if (m_txTimeCapSeconds == 0) {
        stopTxTimeCap();
        return;
    }
    // Läuft gerade ein Sendevorgang, gilt die neue Grenze ab sofort — von
    // vorn gerechnet. Die Alternative (alte Grenze zu Ende laufen lassen)
    // wäre schwerer zu erklären als der Neustart.
    if (m_txTimeCap && m_txTimeCap->isActive()) {
        m_txTimeCap->start(m_txTimeCapSeconds * 1000);
    }
}

void TciServer::startTxTimeCap()
{
    if (m_txTimeCapSeconds <= 0) { return; }
    if (!m_txTimeCap) {
        m_txTimeCap = new QTimer(this);   // parented — stirbt mit dem Server
        m_txTimeCap->setSingleShot(true);
        connect(m_txTimeCap, &QTimer::timeout, this, &TciServer::onTxTimeCapExpired);
    }
    // Einmalig und immer von vorn: jeder neue Sendevorgang bekommt die volle
    // Zeit, auch wenn der vorige kurz zuvor endete.
    m_txTimeCap->start(m_txTimeCapSeconds * 1000);
}

void TciServer::stopTxTimeCap()
{
    if (m_txTimeCap) { m_txTimeCap->stop(); }
}

void TciServer::onTxTimeCapExpired()
{
    if (m_moxOwner.isNull()) { return; }
    auto it = m_clients.find(m_moxOwner.data());
    const QString peer = (it != m_clients.end()) ? it.value()->peer
                                                 : QStringLiteral("(unbekannt)");
    qCWarning(lcTci) << "TciServer: Sendezeit-Deckel von" << m_txTimeCapSeconds
                     << "s erreicht — MOX von" << peer << "wird abgeworfen";
    // Der gemeinsame Weg macht den Rest: Besitzer löschen, entkeyen, Wachhund
    // und Deckel stoppen, melden.
    releaseMoxHeldBy(m_moxOwner.data(), peer,
                     QStringLiteral("hat den Sendezeit-Deckel von %1 s erreicht")
                         .arg(m_txTimeCapSeconds));
    emit moxReleasedOnTimeCap(peer, m_txTimeCapSeconds);
}

void TciServer::setKeyedWatchdog(int intervalMs, int maxUnanswered)
{
    m_keyedWatchdogIntervalMs   = qMax(50, intervalMs);
    m_keyedWatchdogMaxUnanswered = qMax(1, maxUnanswered);
    if (m_keyedWatchdog && m_keyedWatchdog->isActive()) {
        m_keyedWatchdog->start(m_keyedWatchdogIntervalMs);
    }
}

// ── sendeAblehnung() ─────────────────────────────────────────────────────────
//
// Ein abgelehnter Sendewunsch war bisher STUMM. Am Pult faellt das nicht auf
// — dort kommt der Befehl ohnehin von Loopback und geht durch. Auf einer
// Fernbedienung ist es die unangenehmste Form von Nichts: der Bediener
// drueckt, es passiert nichts, und nichts erklaert es. Genau dieselbe
// Gattung Fehler wie eine Pruefung, deren Ergebnis niemand sieht.
//
// TCI verwirft abgelehnte Befehle antwortlos, und daran wird nichts
// geaendert: die Zeile geht AUSSCHLIESSLICH an den ablehnten Client, und nur
// in den Faellen, in denen bisher gar nichts kam. Fremde Clients (WSJT-X,
// N1MM, JTDX) sprechen ueber Loopback und laufen nie in diese Sperre; sie
// bekommen die Zeile also nie zu sehen.
//
//     tx_err:<grund>;
//
// Dieselbe Form wie log_qso_err: — ein Longpath-eigener Befehl, erkennbar
// als solcher, von fremden Clients gefahrlos zu ignorieren.
//
// Die Sperre selbst bleibt unangetastet. Hier wird nur gesagt, DASS und
// WARUM sie gegriffen hat.
void TciServer::sendeAblehnung(const std::shared_ptr<TciClientSession>& session,
                               const QString& grund)
{
    if (!session) { return; }
    session->sendQueue.push(TciSendQueue::Priority::Control,
                            QStringLiteral("tx_err:%1;").arg(grund));
}

void TciServer::bandUndModeDerScheibe(QString* band, QString* mode) const
{
    if (band) { band->clear(); }
    if (mode) { mode->clear(); }

    SliceModel* sl = m_model ? m_model->activeSlice() : nullptr;
    if (!sl) { return; }

    if (band) { *band = bandLabel(bandFromFrequency(sl->frequency())); }
    if (!mode) { return; }

    // ADIF kennt LSB/USB nicht als Betriebsart -- das sind Unterarten von
    // SSB, und ein Datensatz mit MODE=LSB wird abgelehnt oder
    // stillschweigend umgeschrieben. CWL/CWU genauso. Gleiche Zuordnung
    // wie am Pult.
    const QString m = SliceModel::modeName(sl->dspMode());
    if (m == QLatin1String("LSB") || m == QLatin1String("USB")) {
        *mode = QStringLiteral("SSB");
    } else if (m == QLatin1String("CWL") || m == QLatin1String("CWU")) {
        *mode = QStringLiteral("CW");
    } else {
        *mode = m;
    }
}

void TciServer::startKeyedWatchdog()
{
    if (!m_keyedWatchdog) {
        m_keyedWatchdog = new QTimer(this);   // parented — destroyed with server
        connect(m_keyedWatchdog, &QTimer::timeout,
                this, &TciServer::onKeyedWatchdogTick);
    }
    if (!m_keyedWatchdog->isActive()) {
        m_ownerPingsUnanswered = 0;
        m_keyedWatchdog->start(m_keyedWatchdogIntervalMs);
    }
    // Der Sendezeit-Deckel teilt den Lebenszyklus des Wachhunds: er läuft
    // genau dann, wenn ein TCI-Client den Sender hält. Dadurch greifen beide
    // Ausstiege (Abbruch, Ping-Ausfall) ohne weitere Verdrahtung auch für ihn.
    startTxTimeCap();
}

void TciServer::stopKeyedWatchdog()
{
    if (m_keyedWatchdog) { m_keyedWatchdog->stop(); }
    m_ownerPingsUnanswered = 0;
    stopTxTimeCap();   // gemeinsamer Lebenszyklus, siehe startKeyedWatchdog()
}

void TciServer::onKeyedWatchdogTick()
{
    if (m_moxOwner.isNull()) {
        stopKeyedWatchdog();
        return;
    }
    if (m_ownerPingsUnanswered >= m_keyedWatchdogMaxUnanswered) {
        auto it = m_clients.find(m_moxOwner.data());
        const QString peer = (it != m_clients.end()) ? it.value()->peer
                                                     : QStringLiteral("(unknown)");
        releaseMoxHeldBy(m_moxOwner.data(), peer,
                         QStringLiteral("stopped answering pings"));
        return;
    }
    ++m_ownerPingsUnanswered;
    m_moxOwner->ping(QByteArrayLiteral("Longpath-keyed"));
}

void TciServer::onPong(quint64 elapsedTime, const QByteArray& payload)
{
    Q_UNUSED(elapsedTime);
    Q_UNUSED(payload);
    auto* ws = qobject_cast<QWebSocket*>(sender());
    if (ws == nullptr || m_moxOwner.isNull() || m_moxOwner.data() != ws) { return; }
    m_ownerPingsUnanswered = 0;
}

// ── totalResamplerInstances() ─────────────────────────────────────────────────
//
// Phase 16 Task 16.3 (sub-commit b): sums audioResamplers.size() across all
// connected sessions. Exposed for lifecycle test assertions and future
// diagnostic tooling (Phase 22 ClientChainApplet).
// ── FT8-Funde an die App (2026-12-08) ────────────────────────────────────
//
//     ft8_fund:<periode epoch s>,<modus>,<snr>,<dt>,<ton hz>,<freq mhz>,
//              <neues land 0/1>,<land>,<locator>,<an mich 0/1>,
//              <neues grid 0/1>,<rufzeichen>,<nachricht>;
//
// Bis hierher sah die App FT8 nur ueber den Spot-Speicher: je Station eine
// Zeile, nach 120 s weg, nur im sichtbaren Ausschnitt, hoechstens 40. Am
// Mac steht jede Dekodierung als eigene Zeile -- der QSO-Verlauf (CQ,
// Rapport, RR73) ist zu lesen. Die Felder sind die von Ft8Gehoert, also
// genau das, was auch die QSO-Karte bekommt. Die Nachricht steht zuletzt.
void TciServer::appGridsNachlesen()
{
    const QFileInfo fi(LogbookDatei::pfad());
    const qint64 gr = fi.exists() ? fi.size() : 0;
    const qint64 zt = fi.exists() ? fi.lastModified().toMSecsSinceEpoch() : 0;
    if (gr != m_appGridsGroesse || zt != m_appGridsZeit) {
        m_appGrids.leeren();
        if (fi.exists()) { m_appGrids.liesAus(fi.filePath()); }
        m_appGridsGroesse = gr;
        m_appGridsZeit = zt;
    }
}

// Wie spot_zeile Feld 11: das eigene Rufzeichen als Wort (auch in <...>).
bool TciServer::ft8AnMich(const QString& nachricht)
{
    const QString meinRuf = AppSettings::stationCallsign().toUpper();
    if (meinRuf.isEmpty()) { return false; }
    for (QString w : nachricht.toUpper().split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        if (w.size() >= 3 && w.startsWith(QLatin1Char('<')) && w.endsWith(QLatin1Char('>'))) {
            w = w.mid(1, w.size() - 2);
        }
        if (w == meinRuf) { return true; }
    }
    return false;
}

QString TciServer::ft8FundZeile(const Ft8Gehoert& g, bool anMich, bool neuesGrid)
{
    return QStringLiteral("ft8_fund:%1,%2,%3,%4,%5,%6,%7,%8,%9,%10,%11,%12,%13;")
        .arg(QString::number(g.zeit.isValid() ? g.zeit.toSecsSinceEpoch() : 0),
             TciFeld::sicher(g.modus),
             QString::number(g.snrDb),
             QString::number(g.dtSek, 'f', 1),
             QString::number(g.tonHz),
             QString::number(g.freqMHz, 'f', 6),
             g.neuesLand ? QStringLiteral("1") : QStringLiteral("0"),
             TciFeld::sicher(g.land),
             TciFeld::sicher(g.locator))
        .arg(anMich ? QStringLiteral("1") : QStringLiteral("0"),
             neuesGrid ? QStringLiteral("1") : QStringLiteral("0"),
             TciFeld::sicher(g.rufzeichen),
             TciFeld::sicher(g.nachricht));
}

void TciServer::meldeFt8Fund(const Ft8Gehoert& g)
{
    appGridsNachlesen();
    const bool neuesGrid = !m_appGrids.leer() && !g.locator.isEmpty()
                           && g.locator.compare(QStringLiteral("RR73"), Qt::CaseInsensitive) != 0
                           && m_appGrids.istNeu(g.locator);
    const QString zeile = ft8FundZeile(g, ft8AnMich(g.nachricht), neuesGrid);
    m_ft8Funde.append(zeile);
    while (m_ft8Funde.size() > kFt8FundVorrat) { m_ft8Funde.removeFirst(); }
    for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
        auto& session = it.value();
        if (!session->ft8FundAbo || !session->authenticated) { continue; }
        session->sendQueue.push(TciSendQueue::Priority::Control, zeile);
    }
}

void TciServer::meldeFt8AlsoFund(int platz, const Ft8Gehoert& g)
{
    appGridsNachlesen();
    const bool neuesGrid = !m_appGrids.leer() && !g.locator.isEmpty()
                           && g.locator.compare(QStringLiteral("RR73"), Qt::CaseInsensitive) != 0
                           && m_appGrids.istNeu(g.locator);
    // Dieselben Felder wie ft8_fund, davor der Platz. Kein Vorrat: die
    // Spalte der App faengt beim Einschalten leer an, wie im Applet.
    const QString zeile = QStringLiteral("ft8_also_fund:%1,").arg(platz)
        + ft8FundZeile(g, ft8AnMich(g.nachricht), neuesGrid).mid(9);
    for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
        auto& session = it.value();
        if (!session->ft8FundAbo || !session->authenticated) { continue; }
        session->sendQueue.push(TciSendQueue::Priority::Control, zeile);
    }
}

void TciServer::meldeFt8AlsoStand()
{
    if (!m_ft8AlsoQuelle) { return; }
    const QString zeile = QStringLiteral("ft8_also_ist:%1;").arg(m_ft8AlsoQuelle());
    for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
        auto& session = it.value();
        if (!session->ft8FundAbo || !session->authenticated) { continue; }
        session->sendQueue.push(TciSendQueue::Priority::Control, zeile);
    }
}

QString TciServer::wsprFundZeile(const QDateTime& start, const WsprSpot& s)
{
    const auto pk = [](const QString& x) { return QString::fromLatin1(QUrl::toPercentEncoding(x)); };
    return QStringLiteral("wspr_fund:%1,%2,%3,%4,%5,%6,%7,%8;")
        .arg(start.toUTC().toSecsSinceEpoch())
        .arg(int(std::lround(s.snrDb)))
        .arg(QString::number(double(s.dtSec), 'f', 1), QString::number(s.freqMhz, 'f', 6))
        .arg(s.driftHz)
        .arg(pk(s.call), pk(s.locator),
             s.powerDbm >= 0 ? QString::number(s.powerDbm) : QStringLiteral("-"));
}

void TciServer::meldeWsprFenster(const QDateTime& start, const QVector<WsprSpot>& funde)
{
    QStringList neu;
    for (const WsprSpot& s : funde) { neu << wsprFundZeile(start, s); }
    neu << QStringLiteral("wspr_slot:%1,%2;").arg(start.toUTC().toSecsSinceEpoch()).arg(funde.size());
    m_wsprFunde << neu;
    while (m_wsprFunde.size() > kWsprFundVorrat) { m_wsprFunde.removeFirst(); }
    for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
        auto& session = it.value();
        if (!session->wsprFundAbo || !session->authenticated) { continue; }
        for (const QString& z : std::as_const(neu)) {
            session->sendQueue.push(TciSendQueue::Priority::Control, z);
        }
    }
}

void TciServer::meldeWsprStatus(const QString& text)
{
    if (text == m_wsprStatus) { return; }
    m_wsprStatus = text;
    const QString z = QStringLiteral("wspr_status:%1;").arg(QString::fromLatin1(QUrl::toPercentEncoding(text)));
    for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
        auto& session = it.value();
        if (!session->wsprFundAbo || !session->authenticated) { continue; }
        session->sendQueue.push(TciSendQueue::Priority::Control, z);
    }
}

void TciServer::dekoderAnAbonnenten(const QString& zeile)
{
    for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
        auto& session = it.value();
        if (!session->dekoderAbo || !session->authenticated) { continue; }
        session->sendQueue.push(TciSendQueue::Priority::Control, zeile);
    }
}

void TciServer::meldeDekoderText(const QString& art, const QString& text)
{
    if (text.isEmpty()) { return; }
    QString& v = m_dekoderVorrat[art];
    v += text;
    if (v.size() > kDekoderVorrat) { v = v.right(kDekoderVorrat); }
    dekoderAnAbonnenten(QStringLiteral("dekoder_text:%1,%2;")
        .arg(art, QString::fromLatin1(QUrl::toPercentEncoding(text))));
}

void TciServer::meldeDekoderStatus(const QString& art, const QString& status)
{
    if (m_dekoderStatus.value(art) == status && m_dekoderStatus.contains(art)) { return; }
    m_dekoderStatus.insert(art, status);
    dekoderAnAbonnenten(QStringLiteral("dekoder_status:%1,%2;")
        .arg(art, QString::fromLatin1(QUrl::toPercentEncoding(status))));
}

void TciServer::meldeAsrSchalter(bool an)
{
    if (m_asrSchalter == (an ? 1 : 0)) { return; }
    m_asrSchalter = an ? 1 : 0;
    dekoderAnAbonnenten(QStringLiteral("asr_ist:%1;").arg(m_asrSchalter));
}

void TciServer::meldeCpu(double prozent)
{
    const int p = qBound(0, qRound(prozent), 100);
    if (m_cpuProzent == p) { return; }
    m_cpuProzent = p;
    dekoderAnAbonnenten(QStringLiteral("cpu_ist:%1;").arg(p));
}

QString TciServer::warnZeile() const
{
    return QStringLiteral("warn_ist:%1,%2,%3;").arg(m_ovlAdcs,
        m_ovlRot ? QStringLiteral("1") : QStringLiteral("0"),
        m_keinMikro ? QStringLiteral("1") : QStringLiteral("0"));
}

void TciServer::meldeWarn()
{
    m_warnGemeldet = true;
    dekoderAnAbonnenten(warnZeile());
}

void TciServer::meldeUebersteuerung(const QString& adcs, bool rot)
{
    const bool r = !adcs.isEmpty() && rot;
    if (m_warnGemeldet && m_ovlAdcs == adcs && m_ovlRot == r) { return; }
    m_ovlAdcs = adcs;
    m_ovlRot = r;
    meldeWarn();
}

void TciServer::meldeKeinMikro(bool ausgefallen)
{
    if (m_warnGemeldet && m_keinMikro == ausgefallen) { return; }
    m_keinMikro = ausgefallen;
    meldeWarn();
}

void TciServer::meldeAprsRahmen(const QString& zeit, const QString& quelle,
                                const QString& ziel, const QString& pfad,
                                const QString& inhalt)
{
    const auto pk = [](const QString& s) {
        return QString::fromLatin1(QUrl::toPercentEncoding(s));
    };
    const QString z = QStringLiteral("aprs_rahmen:%1,%2,%3,%4,%5;")
        .arg(pk(zeit), pk(quelle), pk(ziel), pk(pfad), pk(inhalt));
    m_aprsRahmen.append(z);
    while (m_aprsRahmen.size() > kAprsVorrat) { m_aprsRahmen.removeFirst(); }
    dekoderAnAbonnenten(z);
}

QString TciServer::sstvBildZeile(const QImage& bild, const QString& modus, bool komplett)
{
    QByteArray jpeg;
    QBuffer puffer(&jpeg);
    puffer.open(QIODevice::WriteOnly);
    bild.save(&puffer, "JPEG", 85);
    return QStringLiteral("sstv_bild:%1,%2,%3;")
        .arg(QString::fromLatin1(QUrl::toPercentEncoding(modus)),
             komplett ? QStringLiteral("1") : QStringLiteral("0"),
             QString::fromLatin1(jpeg.toBase64()));
}

void TciServer::meldeSstvBild(const QImage& bild, const QString& modus, bool komplett)
{
    if (bild.isNull()) { return; }
    const QString z = sstvBildZeile(bild, modus, komplett);
    m_sstvBilder.append(z);
    while (m_sstvBilder.size() > kSstvVorrat) { m_sstvBilder.removeFirst(); }
    dekoderAnAbonnenten(z);
}

QStringList TciServer::ft8PlaetzeZeilen(const Ft8PlaetzeStand& stand)
{
    const auto pk = [](const QString& s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); };
    QStringList z;
    for (int i = 0; i < stand.plaetze.size(); ++i) {
        const Ft8PlatzStand& p = stand.plaetze[i];
        // Zusammensetzen statt .arg(): ein kodiertes „%2C" im Text waere
        // sonst selbst ein Platzhalter.
        z << QStringList{QStringLiteral("ft8_platz:") + QString::number(i), pk(p.partner), pk(p.land),
                         QString::number(p.tonHz), pk(p.zug), QString::number(p.gesendet),
                         QString::number(p.empfangen), QString::number(p.stufe)}
                 .join(QLatin1Char(',')) + QLatin1Char(';');
    }
    for (const Ft8WartenderStand& w : stand.wartende) {
        z << QStringLiteral("ft8_wartend:") + pk(w.partner) + QLatin1Char(',') + pk(w.land)
                 + QLatin1Char(',') + QString::number(w.snr) + QLatin1Char(';');
    }
    z << QStringLiteral("ft8_plaetze_ok:%1,%2;").arg(stand.plaetzeGesamt).arg(stand.sendet ? 1 : 0);
    return z;
}

void TciServer::meldeFt8Plaetze(const Ft8PlaetzeStand& stand)
{
    m_ft8Plaetze = ft8PlaetzeZeilen(stand);
    for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
        auto& session = it.value();
        if (!session->ft8PlaetzeAbo || !session->authenticated) { continue; }
        for (const QString& z : std::as_const(m_ft8Plaetze)) {
            session->sendQueue.push(TciSendQueue::Priority::Control, z);
        }
    }
}

// ── Kiwi-Wasserfallstreifen fuer die App (2026-12-12) ────────────────────
//
//     kiwi_wf:1;   -> Liste (siehe unten), dann jede Zeile jedes Streifens
//     kiwi_wf:0;   -> abbestellen
//     kiwi_strips:;  -> nur die Liste
//
// Liste: je Streifen  kiwi_strip:<nr>,<id>,<name>,<lowHz>,<highHz>,<ton 0/1>,
//        <an 0/1>,<eigen 0/1>;   dann als Schluss  kiwi_strips:<anzahl>;
// Zeile: kiwi_wf:<id>,<lowHz>,<highHz>,<base64 von 256 Bytes, dBm+200>;
//
// Bedienung wie die Knoepfe des Streifens am Mac (nichts davon sendet):
//     kiwi_sound:<id>,1|0;  kiwi_solo:<id>;  kiwi_power:<id>,1|0;
//     kiwi_zoom:<id>,+1|-1;
//  -> kiwi_ok:<befehl>,<id>;  oder  kiwi_err:<befehl>,<id>,<grund>;
//     danach die Liste neu an alle Abonnenten.
QString TciServer::kiwiZeileRahmen(const QString& id, const QVector<float>& binsDbm,
                                   double lowHz, double highHz)
{
    QByteArray werte(kKiwiWerte, char(0));
    const int n = binsDbm.size();
    if (n > 0) {
        for (int i = 0; i < kKiwiWerte; ++i) {
            // Maximum je Abschnitt: ein schmales Signal darf nicht verschwinden.
            int a = int(qint64(i) * n / kKiwiWerte);
            int b = int(qint64(i + 1) * n / kKiwiWerte);
            if (b <= a) { b = a + 1; }
            float m = -1000.0f;
            for (int k = a; k < b && k < n; ++k) { m = std::max(m, binsDbm[k]); }
            const int byte = std::clamp(int(std::lround(m)) + 200, 0, 255);
            werte[i] = char(uchar(byte));
        }
    }
    return QStringLiteral("kiwi_wf:%1,%2,%3,%4;")
        .arg(TciFeld::sicher(id),
             QString::number(qint64(std::llround(lowHz))),
             QString::number(qint64(std::llround(highHz))),
             QString::fromLatin1(werte.toBase64()));
}

void TciServer::kiwiZeile(const QString& id, const QVector<float>& binsDbm,
                          double lowHz, double highHz)
{
    if (highHz > lowHz) {
        const auto alt = m_kiwiBereich.value(id, qMakePair(0.0, 0.0));
        m_kiwiBereich.insert(id, qMakePair(lowHz, highHz));
        // Neuer Bereich (Zoom): die Liste nennt ihn.
        if (std::abs(alt.second - alt.first - (highHz - lowHz)) > 1.0) { kiwiStreifenGeaendert(); }
    }
    bool jemand = false;
    for (auto it = m_clients.cbegin(); it != m_clients.cend(); ++it) {
        if (it.value()->kiwiWfAbo && it.value()->authenticated) { jemand = true; break; }
    }
    if (!jemand || binsDbm.isEmpty()) { return; }
    const qint64 jetzt = QDateTime::currentMSecsSinceEpoch();
    const qint64 zuletzt = m_kiwiLetzteZeileMs.value(id, 0);
    if (jetzt - zuletzt < kKiwiZeileMs) { return; }
    m_kiwiLetzteZeileMs.insert(id, jetzt);
    const QString rahmen = kiwiZeileRahmen(id, binsDbm, lowHz, highHz);
    for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
        auto& session = it.value();
        if (!session->kiwiWfAbo || !session->authenticated) { continue; }
        // Zeilen sind ersetzbar: ein voller Puffer verliert lieber eine.
        session->sendQueue.push(TciSendQueue::Priority::Control, rahmen);
    }
}

void TciServer::kiwiVerzeichnis(const QVector<KiwiVerzeichnisEintrag>& liste,
                                const QString& fehler)
{
    QStringList rahmen;
    if (!fehler.isEmpty()) {
        rahmen << QStringLiteral("kiwi_err:dir,,%1;").arg(TciFeld::sicher(fehler));
    } else {
        int nr = 0;
        for (const KiwiVerzeichnisEintrag& e : liste) {
            rahmen << QStringLiteral("kiwi_dir:%1,%2,%3,%4,%5,%6;")
                .arg(QString::number(nr++), TciFeld::sicher(e.endpoint), TciFeld::sicher(e.name),
                     QString::number(e.km), QString::number(e.users), QString::number(e.usersMax));
        }
        rahmen << QStringLiteral("kiwi_dirs:%1;").arg(liste.size());
    }
    for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
        if (!it.value()->kiwiWfAbo || !it.value()->authenticated) { continue; }
        for (const QString& r : std::as_const(rahmen)) {
            it.value()->sendQueue.push(TciSendQueue::Priority::Control, r);
        }
    }
}

void TciServer::profilSenden(const QString& zeile)
{
    if (!m_profilFrager) { return; }
    auto it = m_clients.find(m_profilFrager.data());
    if (it == m_clients.end() || !it.value()->authenticated) { return; }
    it.value()->sendQueue.push(TciSendQueue::Priority::Control, zeile);
}

HoehenprofilAbfrage* TciServer::profilAbfrage()
{
    if (m_profil) { return m_profil; }
    m_profil = new HoehenprofilAbfrage(this);
    connect(m_profil, &HoehenprofilAbfrage::zwischenstand, this, [this](const QString& t) {
        profilSenden(QStringLiteral("log_profil_status:%1;").arg(TciFeld::sicher(t, 160)));
    });
    connect(m_profil, &HoehenprofilAbfrage::fehlschlag, this, [this](const QString& t) {
        profilSenden(QStringLiteral("log_profil_err:%1;").arg(TciFeld::sicher(t, 200)));
    });
    connect(m_profil, &HoehenprofilAbfrage::fertig, this, [this](const HoehenprofilAbfrage::Fertig& f) {
        const auto& e = f.erg;
        const int n = e.gelaende.size();
        const auto z = [](double v, int st = 1) {
            return std::isfinite(v) ? QString::number(v, 'f', st) : QStringLiteral("nan");
        };
        profilSenden(QStringLiteral("log_profil_kopf:%1,%2,%3,%4,%5,%6,%7,%8,%9,%10,%11,%12,%13,%14,%15,%16,%17,%18,%19;")
            .arg(n).arg(z(e.gesamtKm, 2), z(e.hoeheA), z(e.hoeheB), z(f.ein.antenneA), z(f.ein.antenneB),
                        z(f.ein.freqMHz, 3))
            .arg(f.gipfelA ? 1 : 0).arg(int(e.urteil)).arg(e.hatHorizont ? 1 : 0)
            .arg(e.tangenteA).arg(e.tangenteB)
            .arg(z(e.schnittKm, 2), z(e.schnittHoeheM), z(e.unsicherAKm, 2), z(e.unsicherBKm, 2))
            .arg(e.maxUeberLinieIndex).arg(z(e.schnittUeberGrundM), z(e.streuwinkelGrad, 2)));
        const auto text = [this](const char* art, const QString& t) {
            profilSenden(QStringLiteral("log_profil_text:%1,%2;").arg(QLatin1String(art),
                QString::fromLatin1(QUrl::toPercentEncoding(t))));
        };
        text("titel", f.titel); text("links", f.linksUnten); text("rechts", f.rechtsUnten);
        text("kurz", f.kurz); text("text", f.text); text("quelle", f.quelle); text("genau", f.genauigkeit);
        const auto reihe = [&](const char* name, const QVector<double>& v) {
            QStringList w;
            w.reserve(v.size());
            for (double x : v) { w << z(x); }
            profilSenden(QStringLiteral("log_profil_reihe:%1,%2;").arg(QLatin1String(name), w.join(QLatin1Char(' '))));
        };
        reihe("roh", f.ein.gelaendeM); reihe("gelaende", e.gelaende); reihe("ausbuchtung", e.ausbuchtung);
        reihe("sicht", e.sicht); reihe("fresnel", e.fresnel);
        const auto bits = [](const QVector<bool>& v) {
            QString r; r.reserve(v.size());
            for (bool b : v) { r += b ? QLatin1Char('1') : QLatin1Char('0'); }
            return r;
        };
        profilSenden(QStringLiteral("log_profil_flags:%1,%2,%3;").arg(bits(e.inZone), bits(e.verdeckt), bits(e.unsicher)));
        profilSenden(QStringLiteral("log_profil_ok:%1;").arg(n));
    });
    return m_profil;
}

void TciServer::kiwiTon(const QString& id, const QByteArray& pcm, float faktor)
{
    const qint64 jetzt = QDateTime::currentMSecsSinceEpoch();
    if (m_kiwiTonId != id) {
        if (!m_kiwiTonId.isEmpty() && jetzt - m_kiwiTonMs < 1000) { return; }
        m_kiwiTonId = id;
    }
    m_kiwiTonMs = jetzt;
    bool jemand = false;
    for (auto it = m_clients.cbegin(); it != m_clients.cend(); ++it) {
        if (it.value()->kiwiTonAbo && it.value()->authenticated) { jemand = true; break; }
    }
    if (!jemand) { return; }
    // 24 kHz stereo → 12 kHz mono: je zwei Bilder gemittelt (L+R, zwei Zeiten).
    const float* f = reinterpret_cast<const float*>(pcm.constData());
    const int bilder = int(pcm.size() / qsizetype(2 * sizeof(float)));
    const int n = bilder / 2;
    if (n <= 0) { return; }
    std::vector<float> mono(size_t(n), 0.0f);
    for (int i = 0; i < n; ++i) {
        const int a = 4 * i;
        mono[size_t(i)] = std::clamp((f[a] + f[a + 1] + f[a + 2] + f[a + 3]) * 0.25f * faktor,
                                     -1.0f, 1.0f);
    }
    const QByteArray rahmen = TciBinaryFrame::buildStreamPayload(
        kKiwiTonEmpfaenger, 12000, static_cast<int>(TciSampleType::Int16), n,
        static_cast<int>(TciStreamType::RxAudioStream), 1, mono.data());
    for (auto it = m_clients.cbegin(); it != m_clients.cend(); ++it) {
        if (!it.value()->kiwiTonAbo || !it.value()->authenticated) { continue; }
        QWebSocket* ws = it.key();
        if (!rueckstauFrei(ws)) { continue; }
        ws->sendBinaryMessage(rahmen);
    }
}

void TciServer::kiwiStreifenGeaendert()
{
    if (!m_kiwiListeTimer) {
        m_kiwiListeTimer = new QTimer(this);
        m_kiwiListeTimer->setSingleShot(true);
        m_kiwiListeTimer->setInterval(200);
        connect(m_kiwiListeTimer, &QTimer::timeout, this, [this]() { kiwiListeSenden(nullptr); });
    }
    if (!m_kiwiListeTimer->isActive()) { m_kiwiListeTimer->start(); }
}

void TciServer::kiwiListeSenden(TciClientSession* nur)
{
    QStringList rahmen;
    const QVector<KiwiStreifen> liste = m_kiwiStreifenQuelle ? m_kiwiStreifenQuelle()
                                                             : QVector<KiwiStreifen>{};
    int nr = 0;
    for (const KiwiStreifen& k : liste) {
        const auto b = m_kiwiBereich.value(k.id, qMakePair(0.0, 0.0));
        rahmen << QStringLiteral("kiwi_strip:%1,%2,%3,%4,%5,%6,%7,%8,%9;")
            .arg(QString::number(nr++), TciFeld::sicher(k.id), TciFeld::sicher(k.name),
                 QString::number(qint64(std::llround(b.first))),
                 QString::number(qint64(std::llround(b.second))),
                 k.ton ? QStringLiteral("1") : QStringLiteral("0"),
                 k.an ? QStringLiteral("1") : QStringLiteral("0"),
                 k.eigen ? QStringLiteral("1") : QStringLiteral("0"),
                 QString::number(k.volDb));
    }
    rahmen << QStringLiteral("kiwi_strips:%1;").arg(liste.size());
    const auto schicke = [&rahmen](TciClientSession* s) {
        for (const QString& r : std::as_const(rahmen)) {
            s->sendQueue.push(TciSendQueue::Priority::Control, r);
        }
    };
    if (nur) { schicke(nur); return; }
    for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
        if (it.value()->kiwiWfAbo && it.value()->authenticated) { schicke(it.value().get()); }
    }
}

int TciServer::totalResamplerInstances() const
{
    int total = 0;
    for (auto it = m_clients.cbegin(); it != m_clients.cend(); ++it) {
        total += it.value()->audioResamplers.size();
    }
    return total;
}

// ── activeTxClientCount() ────────────────────────────────────────────────────
//
// Phase 17: returns 1 when m_txAudioActiveClient is set and still connected;
// 0 otherwise (QPointer auto-nulls on socket destruction).
// Used by Phase 22 ClientChainApplet to render the TX badge.
int TciServer::activeTxClientCount() const
{
    return m_txAudioActiveClient.isNull() ? 0 : 1;
}

// ── activeTxClientPeer() ────────────────────────────────────────────────────
//
// Phase 17: returns the peer string of the active TX client,
// or an empty string when there is no active TX client.
QString TciServer::activeTxClientPeer() const
{
    if (m_txAudioActiveClient.isNull()) {
        return {};
    }
    auto it = m_clients.find(m_txAudioActiveClient.data());
    if (it == m_clients.cend()) {
        return {};
    }
    return it.value()->peer;
}

// ── activeTxAudioClient() ────────────────────────────────────────────────────
//
// Phase 22: returns the raw QWebSocket* of the active TX audio client,
// or nullptr when no client holds the TX mutex.
// Not inlined in the header because moc compilation units may include
// TciClientSession.h which forward-declares QWebSocket, preventing
// QPointer<QWebSocket>::data() from instantiating.
QWebSocket* TciServer::activeTxAudioClient() const
{
    return m_txAudioActiveClient.data();
}

// ── handleAudioSubscribe() ────────────────────────────────────────────────────
//
// Phase 16 Task 16.3 (sub-commit b): creates a RESAMPLEF instance for the
// given (session, rx) pair if one doesn't already exist.  Idempotent.
//
// From Thetis TCIServer.cs — audio_start handler stores the rx in
// m_audioStreamEnabled (a HashSet<int>) and instantiates a Resampler from
// its m_rxAudioResamplers Dictionary [v2.10.3.13]. Longpath maps this to
// create_resampleFV (the void*-opaque exported wrapper in resample.c:342-344
// [WDSP TAPR v1.29]) which calls create_resampleF(run=1, size=0, in=0, out=0,
// in_rate, out_rate).  The size=0/null buffers are fine because xresampleFV
// sets in/out/size per-call — verified by reading resample.c:342-360.
void TciServer::handleAudioSubscribe(std::shared_ptr<TciClientSession>& session, int rx)
{
    if (session->audioStreamEnabled.contains(rx)) {
        return;  // idempotent — Thetis HashSet.Add returns false on duplicate
    }
    session->audioStreamEnabled.insert(rx);

    // JE KANAL ein Resampler — die Begründung steht am Feld audioResamplers
    // in TciClientSession.h. Kurz: WDSPs RESAMPLEF kennt keine Kanäle, und ein
    // verschränkter Stereopuffer durch einen einzigen Resampler kommt vermischt
    // und in der falschen Tonhöhe heraus.
    //
    // Beide werden immer angelegt, auch wenn der Client gerade Mono fährt: er
    // darf jederzeit auf Stereo umschalten (audio_stream_channels), und dann
    // soll der zweite Kanal nicht erst mit kaltem Filter anlaufen.
    for (int ch = 0; ch < 2; ++ch) {
        const int key = TciClientSession::resamplerKey(rx, ch);
        if (session->audioResamplers.contains(key)) { continue; }
        const int inRate  = 48000;                        // WDSP RX output is always 48 kHz
        const int outRate = session->audioSampleRate;     // negotiated client rate (default 48000)
        // create_resampleFV(in_rate, out_rate) — from resample.c:342-344 [WDSP v1.29]:
        //   return (void *)create_resampleF(1, 0, 0, 0, in_rate, out_rate);
        // size=0 + null buffers are intentional; xresampleFV sets them per-call.
        void* resampler = create_resampleFV(inRate, outRate);
        if (resampler) {
            session->audioResamplers.insert(key, resampler);
            if (ch == 0) {
                qCInfo(lcTci) << "TciServer: audio resampler created for rx" << rx
                              << "peer" << session->peer
                              << "in_rate" << inRate << "out_rate" << outRate
                              << "(je Kanal einer)";
            }
        } else {
            qCWarning(lcTci) << "TciServer: create_resampleFV failed for rx" << rx
                             << "channel" << ch
                             << "in_rate" << inRate << "out_rate" << outRate;
        }
    }
}

// ── handleAudioUnsubscribe() ──────────────────────────────────────────────────
//
// Phase 16 Task 16.3 (sub-commit b): destroys the RESAMPLEF for the given
// (session, rx) pair and removes it from the subscription set.  Idempotent.
//
// From Thetis TCIServer.cs — audio_stop handler removes the rx from
// m_audioStreamEnabled and disposes the corresponding Resampler [v2.10.3.13].
void TciServer::handleAudioUnsubscribe(std::shared_ptr<TciClientSession>& session, int rx)
{
    if (!session->audioStreamEnabled.contains(rx)) {
        return;  // idempotent
    }
    session->audioStreamEnabled.remove(rx);

    // Beide Kanäle abräumen — sie wurden auch beide angelegt.
    for (int ch = 0; ch < 2; ++ch) {
        auto rIt = session->audioResamplers.find(TciClientSession::resamplerKey(rx, ch));
        if (rIt != session->audioResamplers.end()) {
            // destroy_resampleFV — from resample.c:358-360 [WDSP v1.29]:
            //   destroy_resampleF((RESAMPLEF)ptr);
            destroy_resampleFV(rIt.value());
            session->audioResamplers.erase(rIt);
            if (ch == 0) {
                qCInfo(lcTci) << "TciServer: audio resampler destroyed for rx" << rx
                              << "peer" << session->peer;
            }
        }
    }
}

// ── cleanupResamplers() ───────────────────────────────────────────────────────
//
// Phase 16 Task 16.3 (sub-commit b): destroys all RESAMPLEF instances for the
// given session. Called from onClientDisconnected and stop() to prevent leaks.
void TciServer::cleanupResamplers(std::shared_ptr<TciClientSession>& session)
{
    for (auto rIt = session->audioResamplers.begin();
         rIt != session->audioResamplers.end(); ++rIt) {
        destroy_resampleFV(rIt.value());
    }
    session->audioResamplers.clear();
    session->audioStreamEnabled.clear();
}

// ── onAudioFrameReady() ──────────────────────────────────────────────────────
//
// Phase 16 Task 16.3 (sub-commit c): RX audio tap slot.
// Connected via Qt::DirectConnection — runs on the WDSP DSP thread, not the
// main thread. MUST NOT touch Qt objects (QWebSocket, QTimer, m_clients) —
// those are main-thread owned. Only writes to m_audioRing[slice] which is a
// lock-free AudioRingSpsc safe for one producer (DSP thread) + one consumer
// (main thread drain timer).
//
// Contract of our own RxChannel::processIq (src/core/RxChannel.cpp): the
// audioFrameReady signal fires post-DSP with outI (L) and outQ (R) as
// scratch float arrays of length n at srcRate Hz (always 48000 for WDSP
// RX output).
//
// Until 2026-07-28 this was written in "From Thetis" cite grammar
// naming RxChannel.cpp, which claimed Thetis provenance for a
// Longpath-original file. Thetis has no such file. Rewritten as a
// plain internal cross-reference so it neither overclaims upstream
// attribution nor gets resolved against the Thetis clone. Deliberately
// avoids repeating the old file:line form, which the author-tag
// verifier would match inside this very comment.
//
// Uses tryPushCopy (non-blocking) so the DSP thread never blocks. Overflow
// (ring full) silently drops the oldest portion — audible as a dropout rather
// than a deadlock.
void TciServer::onAudioFrameReady(int slice, const float* L, const float* R,
                                   int n, int srcRate)
{
    (void)srcRate;  // always 48000 per kWdspRxOutputRate in RxChannel.cpp

    if (slice < 0 || slice >= kMaxTciRxSlices) { return; }
    if (!L || !R || n <= 0) { return; }

    // Interleave L[i], R[i] into a local scratch then push into the ring.
    // We use a stack-local buffer to avoid heap alloc on the audio thread.
    // Max n = audioStreamSamples (2048) per the WDSP buffer size contract;
    // stereo interleaved = 2 * 2048 = 4096 floats max.
    constexpr int kInterleaveMax = 2 * 2048;
    float interleaved[kInterleaveMax];
    const int total = std::min(n * 2, kInterleaveMax);
    const int count = total / 2;
    for (int i = 0; i < count; ++i) {
        interleaved[2 * i]     = L[i];
        interleaved[2 * i + 1] = R[i];
    }

    // tryPushCopy: drops the newest bytes on overflow (partial write).
    // Audio ring is single-producer (DSP thread) / single-consumer (main thread).
    m_audioRing[slice].tryPushCopy(
        reinterpret_cast<const uint8_t*>(interleaved),
        total * static_cast<int>(sizeof(float)));
}

// ── mitNormalisiertemNamen() (2026-09-30) ────────────────────────────────────
//
// Macht aus "  TRX :0,TRUE;" die Form "trx:0,TRUE;" — nur der NAME vor dem
// ersten Doppelpunkt wird getrimmt und kleingeschrieben. Die Argumente bleiben
// Zeichen für Zeichen stehen: dort stehen Rufzeichen, Dateinamen und das
// Token, und eine Kleinschreibung wäre dort ein Fehler.
//
// WARUM DAS SEIN MUSS — der Fund, der diese Funktion erzwungen hat:
//
// Die Sendesperre fürs Netz (`trx:`, unten) hat bis zum 2026-09-30 mit
// `trimmed.startsWith("trx:")` geprüft — schreibungsabhängig und ohne den
// Namen zu trimmen. Der Befehlsverteiler dahinter (TciProtocol.cpp:84) liest
// denselben Befehl aber als `parts.at(0).toLower().trimmed()`.
//
// Zwei Parser, ein Befehl, verschiedene Ergebnisse. Die Folge:
//
//     TRX:0,true;     → Sperre sieht "TRX:" ≠ "trx:", greift NICHT
//                       Verteiler macht toLower() → führt AUS
//     trx :0,true;    → dasselbe über das Leerzeichen
//
// Aus dem Netz liess sich der Sender damit tasten, obwohl Fernsenden gesperrt
// war. An Martins Station hängt eine echte Antenne; das ist der schlimmste
// Fehlerfall, den dieser Server hat.
//
// Der Fehler ist nicht "eine Sperre hat ein Zeichen falsch verglichen",
// sondern "die Sperre hat ihren eigenen Parser". Deshalb wird hier EINMAL
// normalisiert und danach reden alle dreizehn Abfangstellen UND der
// Verteiler über denselben Text. Eine neue Abfangstelle kann die Divergenz
// gar nicht mehr einführen.
static QString mitNormalisiertemNamen(const QString& roh)
{
    const int dp = roh.indexOf(QLatin1Char(':'));
    if (dp < 0) {
        // Befehl ohne Argumente (z. B. "ready;") — ganz normalisieren, das
        // abschliessende Semikolon bleibt, wo es ist.
        QString nurName = roh;
        const bool semikolon = nurName.trimmed().endsWith(QLatin1Char(';'));
        nurName = nurName.trimmed();
        if (semikolon) { nurName.chop(1); }
        nurName = nurName.trimmed().toLower();
        return semikolon ? nurName + QLatin1Char(';') : nurName;
    }
    return roh.left(dp).trimmed().toLower() + QLatin1Char(':') + roh.mid(dp + 1);
}

// ── onTextMessageReceived() ──────────────────────────────────────────────────

void TciServer::onTextMessageReceived(const QString& rohMsg)
{
    auto* ws = qobject_cast<QWebSocket*>(sender());
    if (!ws) { return; }
    auto it = m_clients.find(ws);
    if (it == m_clients.end()) { return; }

    // Ab hier gibt es nur noch DIESEN Text. Begründung an
    // mitNormalisiertemNamen(): zwei Parser für denselben Befehl waren ein
    // Loch in der Sendesperre.
    const QString msg = mitNormalisiertemNamen(rohMsg);

    auto& session = it.value();
    session->lastCommand   = msg;
    session->lastCommandAt = QDateTime::currentMSecsSinceEpoch();

    // Phase 3J-1 closeout Item 2 (2026-05-12): firehose for TciLogWindow.
    // Strip the trailing ';' for readability in the log view.  Peer comes
    // from the session struct populated in onNewConnection.
    {
        QString logLine = msg;
        if (logLine.endsWith(QLatin1Char(';'))) {
            logLine.chop(1);
        }
        // Das Token gehoert nicht ins Protokollfenster und nicht in
        // session->lastCommand — beide sind fuer den Bediener sichtbar, und
        // das TCI-Fenster wird beim Suchen nach Fehlern gern weitergereicht.
        // Bis 2026-09-30 stand es dort im Klartext, weil dieser Block VOR dem
        // Anmeldetor laeuft.
        if (logLine.startsWith(QLatin1String("auth:"))) {
            logLine = QStringLiteral("auth:<verdeckt>");
            session->lastCommand = logLine;
        }
        emit messageLogged(QStringLiteral("in"), session->peer, logLine,
                           session->lastCommandAt);
    }

    // ── Anmeldung vor allem anderen (2026-09-30) ─────────────────────────────
    //
    // Begründung an TciClientSession::fromLoopback. Solange eine Verbindung
    // aus dem Netz nicht angemeldet ist, beantwortet der Server ausschließlich
    // `auth:<token>` — kein Lesen, kein Setzen, kein Strom. Auf Loopback ist
    // `authenticated` von vornherein true, dieser ganze Block also wirkungslos.
    if (!session->authenticated) {
        QString t = msg.trimmed();
        if (t.endsWith(QLatin1Char(';'))) { t.chop(1); }
        static const QString kAuth = QStringLiteral("auth:");
        if (!t.startsWith(kAuth, Qt::CaseInsensitive)) {
            // Nicht einmal sagen, was fehlt: wer den Port scannt, soll nicht
            // erfahren, dass hier ein Token erwartet wird.
            return;
        }
        // Beide Seiten in die Vergleichsform bringen: der Code wird als
        // ABCD-EFGH angezeigt, und wer ihn abtippt, laesst den Strich mal
        // weg und schreibt mal klein. Das darf nicht ueber die Anmeldung
        // entscheiden.
        const QString angeboten = normalisierterCode(t.mid(kAuth.size()));
        const QString erwartet  = normalisierterCode(remoteToken());

        // Zeitkonstanter Vergleich: ein früher Abbruch bei der ersten falschen
        // Stelle verrät über die Antwortzeit, wie weit jemand richtig geraten
        // hat. Der Aufwand ist zwei Zeilen, also gibt es keinen Grund dafür.
        bool gleich = (angeboten.size() == erwartet.size()) && !erwartet.isEmpty();
        if (gleich) {
            QChar diff(0);
            for (int i = 0; i < erwartet.size(); ++i) {
                diff = QChar(diff.unicode() | (angeboten.at(i).unicode()
                                             ^ erwartet.at(i).unicode()));
            }
            gleich = (diff.unicode() == 0);
        }

        if (!gleich) {
            merkeFehlversuch(session->peer);
            static constexpr int kMaxAuthAttempts = 3;
            if (++session->authAttempts >= kMaxAuthAttempts) {
                qCWarning(lcTci) << "TciServer:" << session->peer
                                 << "hat sich dreimal falsch angemeldet — getrennt";
                ws->close(QWebSocketProtocol::CloseCodePolicyViolated,
                          QStringLiteral("Anmeldung fehlgeschlagen"));
            }
            return;
        }

        session->authenticated = true;
        m_fehlversuche.remove(session->peer);   // geglueckt: Zaehler weg
        qCInfo(lcTci) << "TciServer:" << session->peer << "angemeldet";
        session->sendQueue.push(TciSendQueue::Priority::Urgent,
                                QStringLiteral("auth:ok;"));
        // Jetzt erst der Init-Burst — bis hierher wusste die Gegenstelle
        // nichts über die Station.
        if (m_protocol) {
            for (const QString& line : m_protocol->buildInitBurst()) {
                session->sendQueue.push(TciSendQueue::Priority::Control, line);
            }
        }
        return;
    }

    // Phase 16 Task 16.3 (sub-commit b): intercept audio_start/audio_stop for
    // per-client subscription state and WDSP resampler lifecycle. This runs
    // BEFORE TciProtocol dispatch because TciProtocol is transport-blind and
    // has no concept of per-client sessions.
    //
    // Phase 17: intercept trx:N,true,tci; / trx:N,false; for TX audio mutex.
    //
    // From Thetis TCIServer.cs:4406-4440 [v2.10.3.13] — audio_start / audio_stop
    // parse the rx index and update m_audioStreamEnabled per-listener.
    // Longpath mirrors: parse rx from stripped command, delegate to
    // handleAudioSubscribe / handleAudioUnsubscribe which manage the QHash.
    {
        QString trimmed = msg.trimmed();
        if (trimmed.endsWith(QLatin1Char(';'))) {
            trimmed.chop(1);
        }
        const QString kAudioStart = QStringLiteral("audio_start:");
        const QString kAudioStop  = QStringLiteral("audio_stop:");
        const QString kIqStart    = QStringLiteral("iq_start:");
        const QString kIqStop     = QStringLiteral("iq_stop:");
        const QString kSpecStart  = QStringLiteral("spectrum_start:");
        const QString kSpecStop   = QStringLiteral("spectrum_stop:");

        // ── QSO eintragen (2026-10-04) ──────────────────────────────────────
        //
        // Longpath-eigener Befehl, so wie `spectrum_span` einer ist. Die
        // Handfunke schickt ihn, Longpath schreibt den Eintrag.
        //
        //     log_qso:<rufzeichen>[,<rst gesendet>[,<rst empfangen>[,<kommentar>]]];
        //     -> log_qso_ok:<rufzeichen>;   oder   log_qso_err:<grund>;
        //
        // Der Kommentar (2026-12-05) ist das Feld „comment“ neben SENT/RCVD
        // im RotorLogbookPanel. Was nach dem dritten Komma kommt, gehoert
        // ganz dazu -- ein Komma im Text schneidet nichts ab. Ein aelteres
        // Longpath nimmt nur die ersten drei Felder und laesst ihn weg.
        //
        // WARUM NUR DAS RUFZEICHEN, RST UND KOMMENTAR: Frequenz, Band, Betriebsart und
        // Zeit nimmt Longpath aus dem laufenden Zustand -- genau wie das Pult
        // es tut (RotorLogbookPanel). Wuerde die Seite sie mitschicken,
        // koennte sie etwas anderes eintragen, als das Geraet gerade macht,
        // und ADIF-Eigenheiten wie "LSB/USB sind keine Betriebsarten, sondern
        // Unterarten von SSB" muessten an zwei Stellen stimmen. Eine Stelle
        // reicht.
        //
        // WARUM NUR ANHAENGEN: kein Loeschen, kein Aendern ueber diesen Weg.
        // Wer einen Kontakt korrigieren will, tut das am Pult, wo er ihn
        // sieht.
        //
        // Geschrieben wird durch LogbookDatei -- dieselbe Stelle, die auch
        // das Pult benutzt. Zwei Programme in derselben Datei waeren genau
        // die Lage, die am 2026-10-03 die Logzeilen zerschrieben hat; hier
        // ginge es um Kontakte.
        {
            QString t = trimmed;
            if (t.startsWith(QStringLiteral("log_qso:"), Qt::CaseInsensitive)) {
                auto antwort = [&](const QString& zeile) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                                            zeile);
                };
                // Token-Pflicht wie bei jedem Netzbefehl.
                if (!session->authenticated) { return; }
                if (giltAlsNetz(*session) && !remoteLogAllowed()) {
                    qCWarning(lcTci)
                        << "TciServer: QSO-Eintrag von" << session->peer
                        << "abgelehnt — Loggen aus dem Netz ist abgeschaltet"
                        << "(TciAllowRemoteLog)";
                    antwort(QStringLiteral("log_qso_err:nicht freigegeben;"));
                    return;
                }

                const QStringList a = t.mid(8).split(QLatin1Char(','));
                const QString ruf = a.value(0).trimmed().toUpper();
                // Ein Rufzeichen ohne Inhalt ist kein Kontakt. Die Laenge
                // begrenzen, damit ein verirrter Rahmen nicht als Rufzeichen
                // in der Datei landet.
                if (ruf.isEmpty() || ruf.size() > 20) {
                    antwort(QStringLiteral("log_qso_err:rufzeichen fehlt;"));
                    return;
                }

                LogEntry e;
                e.call    = ruf;
                e.timeOn  = QDateTime::currentDateTimeUtc();
                e.rstSent = a.value(1, QStringLiteral("59")).trimmed().left(8);
                e.rstRcvd = a.value(2, QStringLiteral("59")).trimmed().left(8);
                if (e.rstSent.isEmpty()) { e.rstSent = QStringLiteral("59"); }
                if (e.rstRcvd.isEmpty()) { e.rstRcvd = QStringLiteral("59"); }
                e.comment = a.mid(3).join(QLatin1Char(',')).trimmed().left(200);

                if (SliceModel* sl = m_model ? m_model->activeSlice() : nullptr) {
                    e.freqMHz = sl->frequency() / 1e6;
                    // Band und Betriebsart kommen aus bandUndModeDerScheibe()
                    // -- derselben Stelle, die `log_dup:` fragt. Siehe dort,
                    // warum das EINE Stelle sein muss.
                    bandUndModeDerScheibe(&e.band, &e.mode);

                    // Transverter (2026-10-28): danach, nicht davor --
                    // bandUndModeDerScheibe() setzt e.band aus der ZF,
                    // und erst hier wird daraus das Band der Antenne.
                    // Ohne Transverter tut die Zeile nichts.
                    TransverterSetup::logbuchFrequenz(
                        std::llround(sl->frequency()), &e.freqMHz, &e.band);
                    const QString m = SliceModel::modeName(sl->dspMode());
                    if (e.mode == QLatin1String("SSB")
                        && (m == QLatin1String("LSB")
                            || m == QLatin1String("USB"))) {
                        e.submode = m;
                    }
                }

                QString fehler;
                if (!LogbookDatei::anhaengen(e, &fehler)) {
                    qCWarning(lcTci) << "TciServer: QSO-Eintrag" << ruf
                                     << "nicht geschrieben —" << fehler;
                    // Auch dieser Text geht durch TciFeld::sicher. Er kommt
                    // zwar von Qt und nicht von draussen -- aber er enthaelt
                    // einen Dateipfad, und ein Komma darin schneidet die
                    // Meldung auf der Gegenseite ab (`tci.js` teilt an
                    // Kommas und nimmt das erste Stueck). Mehr Zeichen als
                    // sonst: ein Satz ist kein Rufzeichen.
                    antwort(QStringLiteral("log_qso_err:%1;")
                                .arg(TciFeld::sicher(fehler, 200)));
                    return;
                }
                qCInfo(lcTci) << "TciServer: QSO eingetragen —" << ruf
                              << e.rstSent << "/" << e.rstRcvd
                              << "auf" << (e.band.isEmpty()
                                               ? QStringLiteral("(kein Band)")
                                               : e.band)
                              << "von" << session->peer;
                antwort(QStringLiteral("log_qso_ok:%1;")
                            .arg(TciFeld::sicher(ruf)));
                return;
            }
        }

        // ── ADIF-Datei aus der App einlesen (2026-12-14) ──────────────────
        //
        //   log_import:<id>,<teil>,<teile>,<base64>;   Teil 0 .. teile-1, der
        //       Reihe nach; nach dem letzten:
        //       -> log_import_vorschau:<id>,<in der datei>,<neu>,<schon da>,<angereichert>;
        //          GESCHRIEBEN WIRD NOCH NICHTS.
        //   log_import_ok:<id>;      die App hat die Vorschau bestaetigt:
        //       datierte Kopie wie LogbookWindow::makeBackup, dann
        //       zusammenfuehren wie LogbookWindow::importEntries (AdifLog::merge
        //       gegen den JETZIGEN Stand der Datei), schreiben, neu laden lassen
        //       -> log_import_fertig:<id>,<neu>,<schon da>,<angereichert>,<kopie%>;
        //   log_import_ab:<id>;      verwerfen
        //   Fehler: log_import_err:<id>,<grund%>;
        //
        // Dieselbe Sperre wie Lesen/Eintragen (TciAllowRemoteLog). Hoechstens
        // 32 MB Base64; ein Import zugleich. Dieselbe Rueckfrage wie am Mac,
        // nur in der App gestellt -- Martins Regel: das Log nie verlieren.
        {
            const QString t = trimmed;
            const QString kopf = t.section(QLatin1Char(':'), 0, 0).trimmed().toLower();
            if (kopf == QStringLiteral("log_import") || kopf == QStringLiteral("log_import_ok")
                || kopf == QStringLiteral("log_import_ab")) {
                const auto pk = [](const QString& x) { return QString::fromLatin1(QUrl::toPercentEncoding(x)); };
                const QStringList a = t.mid(kopf.size() + 1).split(QLatin1Char(','));
                QString id = a.value(0).trimmed().left(40);
                // Nur Buchstaben, Ziffern, _ und -: die Kennung geht mit .arg()
                // zurueck, und ein %2 darin waere ein Platzhalter.
                id.remove(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]")));
                const auto fehler = [&](const QString& g) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("log_import_err:%1,%2;").arg(pk(id), pk(g)));
                };
                if (!session->authenticated) { return; }
                if (giltAlsNetz(*session) && !remoteLogAllowed()) { fehler(QStringLiteral("not allowed")); return; }
                if (id.isEmpty()) { fehler(QStringLiteral("no id")); return; }
                const qint64 jetzt = QDateTime::currentMSecsSinceEpoch();
                if (!m_logImport.id.isEmpty() && jetzt - m_logImport.seit > 10 * 60 * 1000) { m_logImport = LogImport{}; }

                if (kopf == QStringLiteral("log_import_ab")) {
                    if (m_logImport.id == id && m_logImport.von == session.get()) { m_logImport = LogImport{}; }
                    return;
                }
                const QString pfad = LogbookDatei::pfad();
                if (kopf == QStringLiteral("log_import")) {
                    const int teil = a.value(1).toInt(), teile = a.value(2).toInt();
                    if (teile <= 0 || teil < 0 || teil >= teile) { fehler(QStringLiteral("bad part")); return; }
                    if (teil == 0) {
                        if (!m_logImport.id.isEmpty() && m_logImport.id != id && m_logImport.von != session.get()) {
                            fehler(QStringLiteral("another import is running"));
                            return;
                        }
                        m_logImport = LogImport{};
                        m_logImport.id = id; m_logImport.von = session.get(); m_logImport.teile = teile; m_logImport.seit = jetzt;
                    }
                    if (m_logImport.id != id || m_logImport.von != session.get() || teil != m_logImport.naechster
                        || teile != m_logImport.teile) {
                        m_logImport = LogImport{};
                        fehler(QStringLiteral("parts out of order"));
                        return;
                    }
                    m_logImport.b64 += a.value(3).trimmed().toLatin1();
                    m_logImport.seit = jetzt;
                    m_logImport.naechster = teil + 1;
                    if (m_logImport.b64.size() > 32 * 1024 * 1024) {
                        m_logImport = LogImport{};
                        fehler(QStringLiteral("file too large"));
                        return;
                    }
                    if (m_logImport.naechster < teile) { return; }
                    m_logImport.adif = QByteArray::fromBase64(m_logImport.b64);
                    m_logImport.b64.clear();
                    const QVector<LogEntry> rein = AdifLog::parse(m_logImport.adif);
                    if (rein.isEmpty()) {
                        m_logImport = LogImport{};
                        fehler(QStringLiteral("no contacts found in that file (ADIF records end with <EOR>)"));
                        return;
                    }
                    QString err;
                    const QVector<LogEntry> da = QFile::exists(pfad) ? AdifLog::read(pfad, &err) : QVector<LogEntry>{};
                    if (!err.isEmpty()) { m_logImport = LogImport{}; fehler(err); return; }
                    const AdifLog::MergeResult r = AdifLog::merge(da, rein);
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("log_import_vorschau:%1,%2,%3,%4,%5;")
                            .arg(pk(id)).arg(rein.size()).arg(r.added).arg(r.skipped).arg(r.enriched));
                    return;
                }
                // log_import_ok
                if (m_logImport.id != id || m_logImport.von != session.get() || m_logImport.adif.isEmpty()) {
                    fehler(QStringLiteral("nothing to import (expired?)"));
                    return;
                }
                const QVector<LogEntry> rein = AdifLog::parse(m_logImport.adif);
                m_logImport = LogImport{};
                QString err;
                const QVector<LogEntry> da = QFile::exists(pfad) ? AdifLog::read(pfad, &err) : QVector<LogEntry>{};
                if (!err.isEmpty()) { fehler(err); return; }
                const AdifLog::MergeResult r = AdifLog::merge(da, rein);
                if (r.added == 0 && r.enriched == 0) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("log_import_fertig:%1,0,%2,0,;").arg(pk(id)).arg(r.skipped));
                    return;
                }
                // Wie LogbookWindow::makeBackup: <datei>.<yyyyMMdd-hhmmss>.bak
                QString kopie;
                if (QFile::exists(pfad)) {
                    kopie = pfad + QStringLiteral(".")
                          + QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-hhmmss"))
                          + QStringLiteral(".bak");
                    for (int n = 2; QFile::exists(kopie) && n < 100; ++n) {
                        kopie = pfad + QStringLiteral(".")
                              + QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-hhmmss"))
                              + QStringLiteral("-%1.bak").arg(n);
                    }
                    if (!QFile::copy(pfad, kopie)) {
                        // Ohne Kopie wird nicht geschrieben -- am Mac fragt das
                        // Fenster an dieser Stelle; vom Telefon aus gibt es kein
                        // „trotzdem".
                        fehler(QStringLiteral("couldn't make a backup first, nothing changed"));
                        return;
                    }
                }
                if (!LogbuchAendern::schreiben(pfad, r.merged, &err)) {
                    fehler(err.isEmpty() ? QStringLiteral("couldn't save the log, the old file is untouched") : err);
                    return;
                }
                qCInfo(lcTci) << "TciServer: ADIF-Import von" << session->peer << "--" << r.added
                              << "neu," << r.enriched << "ergaenzt, Kopie" << kopie;
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("log_import_fertig:%1,%2,%3,%4,%5;")
                        .arg(pk(id)).arg(r.added).arg(r.skipped).arg(r.enriched)
                        .arg(pk(QFileInfo(kopie).fileName())));
                emit logbuchGeaendert();
                return;
            }
        }

        // ── NR-Zaehlung (2026-12-14) ────────────────────────────────────────
        //   nr_zaehlung:;  -> nr_zaehlung:1;
        // Seit heute zaehlt rx_nr_enable_ex wie Thetis ab 1 (1 = NR1); vorher
        // ab 0. Die App fragt, um alte und neue Fassung auseinanderzuhalten;
        // ein aelteres Longpath schweigt.
        if (trimmed.compare(QStringLiteral("nr_zaehlung:"), Qt::CaseInsensitive) == 0
            || trimmed.compare(QStringLiteral("nr_zaehlung"), Qt::CaseInsensitive) == 0) {
            if (!session->authenticated) { return; }
            session->sendQueue.push(TciSendQueue::Priority::Control, QStringLiteral("nr_zaehlung:1;"));
            return;
        }

        // ── Upload-Warteschlange lesen (2026-12-14) ────────────────────────
        //   log_upload:;  -> log_upload_ist:<gesamt>,<dienst%>:<n>|...;
        // Nur eingerichtete Dienste; nur lesen -- Nachholen bleibt Longpaths
        // eigene Sache (nach dem Start und nach jedem durchgegangenen QSO).
        {
            const QString t = trimmed;
            const QString kopf = t.section(QLatin1Char(':'), 0, 0).trimmed().toLower();
            if (kopf == QStringLiteral("log_upload") || kopf == QStringLiteral("log_upload;")) {
                if (!session->authenticated) { return; }
                if (giltAlsNetz(*session) && !remoteLogAllowed()) {
                    session->sendQueue.push(TciSendQueue::Priority::Control, QStringLiteral("log_upload_err:not%20allowed;"));
                    return;
                }
                int gesamt = 0;
                QStringList teile;
                if (m_uploadStandQuelle) {
                    for (const QPair<QString, int>& d : m_uploadStandQuelle()) {
                        gesamt += qMax(0, d.second);
                        teile << QString::fromLatin1(QUrl::toPercentEncoding(d.first)) + QLatin1Char(':')
                                     + QString::number(qMax(0, d.second));
                    }
                }
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("log_upload_ist:") + QString::number(gesamt) + QLatin1Char(',')
                        + teile.join(QLatin1Char('|')) + QLatin1Char(';'));
                return;
            }
        }

        // ── SOTA-Gipfel nachtragen aus der App (2026-12-14) ───────────────
        //
        // Wie Logbook > SOTA... (LogbookWindow::sotaNachtragen): die
        // Aktivierungsliste (CSV von sotadata) in Stuecken wie log_import,
        //   log_sota:<id>,<teil>,<teile>,<base64>;
        //   -> log_sota_vorschau:<id>,<schon gesetzt>,<tage ohne qso>,<format%>,
        //        <mehrdeutig%>,<zeilen>;   zeilen = '|'-getrennt, je Zeile
        //        <utc%>:<ruf%>:<band%>:<mode%>:<gipfel%>:<s2s%>:<vorgewaehlt>:<hinweis%>
        //   log_sota_ok:<id>,<i>.<i>...;   die angehakten Zeilen
        //   -> log_sota_fertig:<id>,<anzahl>,<sicherung%>;
        //   log_sota_err:<id>,<grund%>;
        // Geschrieben wird erst nach log_sota_ok, gegen den JETZIGEN Stand
        // der Datei (die Kontakte am ganzen Datensatz wiedergefunden), mit
        // Sicherung <datei>.before-sota-<zeit> vorher -- ohne sie gar nicht.
        {
            const QString t = trimmed;
            const QString kopf = t.section(QLatin1Char(':'), 0, 0).trimmed().toLower();
            if (kopf == QStringLiteral("log_sota") || kopf == QStringLiteral("log_sota_ok")) {
                const auto pk = [](const QString& x) { return QString::fromLatin1(QUrl::toPercentEncoding(x)); };
                const QStringList a = t.mid(kopf.size() + 1).split(QLatin1Char(','));
                QString id = a.value(0).trimmed().left(40);
                // Nur Buchstaben, Ziffern, _ und -: die Kennung geht mit .arg()
                // zurueck, und ein %2 darin waere ein Platzhalter.
                id.remove(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]")));
                const auto fehler = [&](const QString& g) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("log_sota_err:%1,%2;").arg(pk(id), pk(g)));
                };
                if (!session->authenticated) { return; }
                if (giltAlsNetz(*session) && !remoteLogAllowed()) { fehler(QStringLiteral("not allowed")); return; }
                if (id.isEmpty()) { fehler(QStringLiteral("no id")); return; }
                const qint64 jetzt = QDateTime::currentMSecsSinceEpoch();
                if (!m_logSota.id.isEmpty() && jetzt - m_logSota.seit > 30 * 60 * 1000) { m_logSota = LogSota{}; }
                const QString pfad = LogbookDatei::pfad();
                QString err;

                if (kopf == QStringLiteral("log_sota")) {
                    const int teil = a.value(1).toInt(), teile = a.value(2).toInt();
                    if (teile <= 0 || teil < 0 || teil >= teile) { fehler(QStringLiteral("bad part")); return; }
                    if (teil == 0) {
                        if (!m_logSota.id.isEmpty() && m_logSota.von != session.get()) {
                            fehler(QStringLiteral("another SOTA check is running"));
                            return;
                        }
                        m_logSota = LogSota{};
                        m_logSota.id = id; m_logSota.von = session.get(); m_logSota.teile = teile; m_logSota.seit = jetzt;
                    }
                    if (m_logSota.id != id || m_logSota.von != session.get() || teil != m_logSota.naechster
                        || teile != m_logSota.teile) {
                        m_logSota = LogSota{};
                        fehler(QStringLiteral("parts out of order"));
                        return;
                    }
                    m_logSota.b64 += a.value(3).trimmed().toLatin1();
                    m_logSota.seit = jetzt;
                    m_logSota.naechster = teil + 1;
                    if (m_logSota.b64.size() > 8 * 1024 * 1024) { m_logSota = LogSota{}; fehler(QStringLiteral("file too large")); return; }
                    if (m_logSota.naechster < teile) { return; }

                    const SotaNachtrag::Datei d = SotaNachtrag::leseCsv(QByteArray::fromBase64(m_logSota.b64), &err);
                    m_logSota.b64.clear();
                    if (d.zeilen.isEmpty()) {
                        m_logSota = LogSota{};
                        fehler(err.isEmpty() ? QStringLiteral("no activations found in that file") : err);
                        return;
                    }
                    const QVector<LogEntry> log = QFile::exists(pfad) ? AdifLog::read(pfad, &err) : QVector<LogEntry>{};
                    if (!err.isEmpty()) { m_logSota = LogSota{}; fehler(err); return; }
                    const SotaNachtrag::Ergebnis erg = SotaNachtrag::vorschlaege(log, d);
                    QStringList zeilen;
                    for (const SotaNachtrag::Vorschlag& v : erg.vorschlaege) {
                        if (v.index < 0 || v.index >= log.size()) { continue; }
                        const LogEntry& e = log.at(v.index);
                        // Den Locator des Gipfels holen lassen, wie der Dialog am Mac.
                        SotaGipfelVerzeichnis::instanz().anfragen(v.gipfel);
                        SotaGipfelVerzeichnis::instanz().anfragen(v.gegenGipfel);
                        m_logSota.datensaetze << e.toAdifRecord();
                        m_logSota.gipfel << v.gipfel;
                        m_logSota.gegenGipfel << v.gegenGipfel;
                        zeilen << QStringList{
                            pk(e.timeOn.toUTC().toString(QStringLiteral("yyyy-MM-dd HH:mm"))),
                            pk(e.call), pk(e.band), pk(e.mode), pk(v.gipfel), pk(v.gegenGipfel),
                            v.vorgewaehlt ? QStringLiteral("1") : QStringLiteral("0"), pk(v.hinweis)}
                            .join(QLatin1Char(':'));
                    }
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("log_sota_vorschau:%1,%2,%3,%4,%5,%6;")
                            .arg(pk(id)).arg(erg.schonGesetzt).arg(erg.tageOhneQso)
                            .arg(pk(d.format), pk(erg.mehrdeutig.join(QStringLiteral("; "))),
                                 zeilen.join(QLatin1Char('|'))));
                    return;
                }

                // log_sota_ok
                if (m_logSota.id != id || m_logSota.von != session.get() || m_logSota.datensaetze.isEmpty()) {
                    fehler(QStringLiteral("nothing to apply (expired?)"));
                    return;
                }
                const LogSota stand = m_logSota;
                m_logSota = LogSota{};
                QVector<LogEntry> neu = QFile::exists(pfad) ? AdifLog::read(pfad, &err) : QVector<LogEntry>{};
                if (!err.isEmpty()) { fehler(err); return; }
                QVector<SotaNachtrag::Vorschlag> gewaehlt;
                QSet<int> vergeben;
                for (const QString& teil : a.value(1).split(QLatin1Char('.'), Qt::SkipEmptyParts)) {
                    bool ok = false;
                    const int i = teil.toInt(&ok);
                    if (!ok || i < 0 || i >= stand.datensaetze.size()) { continue; }
                    // Am ganzen Datensatz wiederfinden -- der Index von damals kann
                    // nach einem neuen QSO auf den Nachbarn zeigen.
                    int gefunden = -1;
                    for (int k = 0; k < neu.size(); ++k) {
                        if (!vergeben.contains(k) && neu.at(k).toAdifRecord() == stand.datensaetze.at(i)) { gefunden = k; break; }
                    }
                    if (gefunden < 0) { continue; }
                    vergeben.insert(gefunden);
                    SotaNachtrag::Vorschlag v;
                    v.index = gefunden;
                    v.gipfel = stand.gipfel.at(i);
                    v.gegenGipfel = stand.gegenGipfel.at(i);
                    gewaehlt << v;
                }
                if (gewaehlt.isEmpty()) { fehler(QStringLiteral("none of the chosen contacts were found in the log")); return; }
                const int n = SotaNachtrag::anwenden(neu, gewaehlt);
                if (n == 0) { fehler(QStringLiteral("nothing changed")); return; }
                for (const SotaNachtrag::Vorschlag& v : gewaehlt) {
                    SotaGipfelVerzeichnis::instanz().wendeGipfelLocatorAn(neu[v.index]);
                }
                QString ziel;
                if (QFile::exists(pfad)) {
                    ziel = pfad + QStringLiteral(".before-sota-")
                         + QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss"));
                    for (int n = 2; QFile::exists(ziel) && n < 100; ++n) {
                        ziel = pfad + QStringLiteral(".before-sota-")
                             + QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss"))
                             + QStringLiteral("-%1").arg(n);
                    }
                    if (!QFile::copy(pfad, ziel)) {
                        fehler(QStringLiteral("couldn't back up the log, nothing changed"));
                        return;
                    }
                }
                if (!LogbuchAendern::schreiben(pfad, neu, &err)) {
                    fehler(err.isEmpty() ? QStringLiteral("couldn't save the log, the old file is untouched") : err);
                    return;
                }
                qCInfo(lcTci) << "TciServer: SOTA-Gipfel an" << n << "Kontakten nachgetragen von"
                              << session->peer << "-- Sicherung" << ziel;
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("log_sota_fertig:%1,%2,%3;").arg(pk(id)).arg(n).arg(pk(QFileInfo(ziel).fileName())));
                emit logbuchGeaendert();
                return;
            }
        }

        // ── Einen Kontakt bearbeiten oder loeschen (2026-12-12) ────────────
        //
        //   log_detail:<yyyymmdd>,<hhmmss>,<ruf>,<band>,<mode>;
        //       -> log_detail_ist:<feld>=<wert>,...;   (Felder wie der
        //          Bearbeiten-Dialog am Mac, siehe LogbuchAendern::felder)
        //   log_edit:<yyyymmdd>,<hhmmss>,<ruf>,<band>,<mode>,<feld>=<wert>,...;
        //       -> log_edit_ok:<ruf>;   oder log_edit_err:<grund>;
        //   log_delete:<yyyymmdd>,<hhmmss>,<ruf>,<band>,<mode>;
        //       -> log_delete_ok:<ruf>; oder log_delete_err:<grund>;
        //
        // Werte prozentkodiert (UTF-8). Dieselbe Sperre wie Lesen und
        // Eintragen (TciAllowRemoteLog). Die Rueckfrage vor dem Loeschen
        // stellt die App, wie LogbookWindow::deleteSelected am Mac.
        {
            const QString t = trimmed;
            const QString kopf = t.section(QLatin1Char(':'), 0, 0).trimmed().toLower();
            // ── log_karte; (2026-12-12) -- „QSO Map" der App wie QsoMapWindow:
            // jeder Kontakt mit lesbarem Locator als Punkt, dazu, wie viele
            // ohne Locator fehlen (das Fenster sagt es, statt still weniger
            // Punkte zu zeichnen). Juengster zuerst.
            //   -> log_karte_ist:<gesamt>,<ohne loc>,<loc>:<ruf>:<band>:<yyyymmdd>|...;
            // Gesperrt wie log_last.
            if (kopf == QStringLiteral("log_karte") || kopf == QStringLiteral("log_karte;")) {
                const auto antwort = [&](const QString& z) {
                    session->sendQueue.push(TciSendQueue::Priority::Control, z);
                };
                if (!session->authenticated) { return; }
                if (giltAlsNetz(*session) && !remoteLogAllowed()) {
                    antwort(QStringLiteral("log_karte_err:nicht freigegeben;"));
                    return;
                }
                QVector<LogEntry> alle;
                {
                    QFile f(LogbookDatei::pfad());
                    if (f.open(QIODevice::ReadOnly)) { alle = AdifLog::parse(f.readAll()); }
                }
                std::stable_sort(alle.begin(), alle.end(), [](const LogEntry& x, const LogEntry& y) {
                    if (x.timeOn.isValid() != y.timeOn.isValid()) { return x.timeOn.isValid(); }
                    return x.timeOn > y.timeOn;
                });
                static const QRegularExpression kLoc(
                    QStringLiteral("^[A-Ra-r]{2}[0-9]{2}([A-Xa-x]{2}([0-9]{2})?)?$"));
                const auto rein = [](QString x) {
                    x = TciFeld::sicher(x, 20);
                    x.remove(QLatin1Char(':')); x.remove(QLatin1Char('|'));
                    return x;
                };
                QStringList punkte;
                int ohne = 0;
                for (const LogEntry& e : alle) {
                    const QString loc = e.gridSquare.trimmed();
                    if (!kLoc.match(loc).hasMatch()) { ++ohne; continue; }
                    if (punkte.size() >= 20000) { ++ohne; continue; }
                    punkte << loc.toUpper() + QLatin1Char(':') + rein(e.call) + QLatin1Char(':')
                              + rein(e.band) + QLatin1Char(':')
                              + (e.timeOn.isValid() ? e.timeOn.toUTC().toString(QStringLiteral("yyyyMMdd"))
                                                    : QString())
                              // 5. Feld: bestaetigt (QSL, LoTW oder eQSL) -- fuer das
                              // Gitter wie LocatorMosaik::baue (2026-12-12).
                              + (QsoConfirmation::isConfirmed(e) ? QStringLiteral(":1") : QStringLiteral(":0"))
                              // 6. Feld: Betriebsart -- fuer „FT8 only" der Locator-Jagd
                              // (LocatorMosaik::baue zaehlt dann nur FT8).
                              // Wie QsoMapWindow::anzeigeModus: FT4 statt MFSK, aber SSB statt USB/LSB
                              // -- fuer den Betriebsart-Filter der Karte (2026-12-12).
                              + QLatin1Char(':') + rein([&e]() {
                                    const QString sub = e.submode.trimmed().toUpper();
                                    return (!sub.isEmpty() && sub != QLatin1String("USB") && sub != QLatin1String("LSB"))
                                               ? sub : e.mode.trimmed().toUpper();
                                }());
                }
                antwort(QStringLiteral("log_karte_ist:%1,%2,%3;")
                            .arg(alle.size()).arg(ohne).arg(punkte.join(QLatin1Char('|'))));
                return;
            }

            // ── sat_sicht; (2026-12-12) -- „Satellites" der QSO Map der App wie
            // QsoMapWindow::refreshSatellites: Subsatellitenpunkt, Name und
            // Hoehe ueber dem Horizont, nur was JETZT ueber dem eigenen
            // Horizont steht. Kein Logbuchinhalt, daher ohne TciAllowRemoteLog.
            //   -> sat_sicht_ist:<name>:<lat>:<lon>:<elev>:<hoehe km>|...;
            if (kopf == QStringLiteral("sat_sicht") || kopf == QStringLiteral("sat_sicht;")) {
                if (!session->authenticated) { return; }
                const QVector<SatelliteSight> sichten = m_satQuelle ? m_satQuelle() : QVector<SatelliteSight>{};
                QStringList teile;
                for (const SatelliteSight& s : sichten) {
                    QString name = TciFeld::sicher(s.name, 24);
                    name.remove(QLatin1Char(':')); name.remove(QLatin1Char('|'));
                    name.remove(QLatin1Char(';')); name.remove(QLatin1Char(','));
                    if (name.isEmpty()) { continue; }
                    teile << name + QLatin1Char(':') + QString::number(s.subLatDeg, 'f', 2)
                             + QLatin1Char(':') + QString::number(s.subLonDeg, 'f', 2)
                             + QLatin1Char(':') + QString::number(qRound(s.elevationDeg))
                             + QLatin1Char(':') + QString::number(qRound(s.altitudeKm));
                    if (teile.size() >= 200) { break; }
                }
                session->sendQueue.push(TciSendQueue::Priority::Control,
                                        QStringLiteral("sat_sicht_ist:%1;").arg(teile.join(QLatin1Char('|'))));
                return;
            }

            if (kopf == QStringLiteral("log_detail") || kopf == QStringLiteral("log_edit")
                || kopf == QStringLiteral("log_delete") || kopf == QStringLiteral("log_profil")) {
                const auto antwort = [&](const QString& z) {
                    session->sendQueue.push(TciSendQueue::Priority::Control, z);
                };
                if (!session->authenticated) { return; }
                if (giltAlsNetz(*session) && !remoteLogAllowed()) {
                    antwort(QStringLiteral("%1_err:nicht freigegeben;").arg(kopf));
                    return;
                }
                const QStringList a = t.section(QLatin1Char(':'), 1).split(QLatin1Char(','));
                const auto ent = [](const QString& s) {
                    return QUrl::fromPercentEncoding(s.trimmed().toUtf8());
                };
                LogbuchAendern::Schluessel k{a.value(0).trimmed(), a.value(1).trimmed(),
                                             ent(a.value(2)), ent(a.value(3)), ent(a.value(4))};
                const QString pfad = LogbookDatei::pfad();
                QString fehler;
                QVector<LogEntry> alle = AdifLog::read(pfad, &fehler);
                // Nur auf einer vollstaendig gelesenen Datei aendern: wer
                // halb gelesen zurueckschreibt, verliert den Rest.
                if (!fehler.isEmpty()) {
                    antwort(QStringLiteral("%1_err:%2;").arg(kopf, TciFeld::sicher(fehler, 200)));
                    return;
                }
                const int i = LogbuchAendern::finde(alle, k);
                if (i < 0) {
                    antwort(QStringLiteral("%1_err:%2;").arg(kopf,
                        i == -2 ? QStringLiteral("mehrdeutig") : QStringLiteral("nicht gefunden")));
                    return;
                }
                // log_profil:<schluessel>[,<antA>,<antB>]; (2026-12-12) -- das
                // Hoehenprofil wie „Profile" in der Stationskarte
                // (HoehenprofilAbfrage). Antworten kommen spaeter:
                //   log_profil_status:<text>;  waehrend Gipfel/Hoehen geholt werden
                //   log_profil_kopf:<n>,<km>,<hoeheA>,<hoeheB>,<antA>,<antB>,<MHz>,
                //       <gipfelA>,<urteil 0-3>,<horizont>,<tangA>,<tangB>,<schnittKm>,
                //       <schnittHoeheM>,<unsicherAKm>,<unsicherBKm>,<maxIdx>,
                //       <schnittUeberGrundM>,<streuwinkelGrad>;
                //   log_profil_text:<titel|links|rechts|kurz|text|quelle|genau>,<prozentkodiert>;
                //   log_profil_reihe:<roh|gelaende|ausbuchtung|sicht|fresnel>,<w w w ...>;
                //   log_profil_flags:<inZone>,<verdeckt>,<unsicher>;   je Punkt 0/1
                //   log_profil_ok:<n>;   oder   log_profil_err:<grund>;
                if (kopf == QStringLiteral("log_profil")) {
                    bool okA = false, okB = false;
                    const double antA = a.value(5).trimmed().toDouble(&okA);
                    const double antB = a.value(6).trimmed().toDouble(&okB);
                    m_profilFrager = ws;
                    profilAbfrage()->start(alle.at(i),
                        AppSettings::instance().value(QStringLiteral("StationGridSquare"), QString{})
                            .toString().trimmed(),
                        okA ? antA : -1.0, okB ? antB : -1.0);
                    return;
                }
                if (kopf == QStringLiteral("log_detail")) {
                    const QHash<QString, QString> f = LogbuchAendern::felder(alle.at(i));
                    QStringList teile;
                    for (const char* n : {"call", "utc", "band", "mode", "submode", "rst_s", "rst_r",
                                          "grid", "mygrid", "myact", "theiract", "name", "qth",
                                          "country", "comment"}) {
                        const QString key = QString::fromLatin1(n);
                        teile << key + QLatin1Char('=')
                                     + QString::fromLatin1(QUrl::toPercentEncoding(f.value(key)));
                    }
                    antwort(QStringLiteral("log_detail_ist:%1;").arg(teile.join(QLatin1Char(','))));
                    return;
                }
                const QString ruf = alle.at(i).call;
                if (kopf == QStringLiteral("log_edit")) {
                    QHash<QString, QString> neu;
                    for (int j = 5; j < a.size(); ++j) {
                        const QString p = a.at(j);
                        const int gl = p.indexOf(QLatin1Char('='));
                        if (gl <= 0) { continue; }
                        neu.insert(p.left(gl).trimmed().toLower(), ent(p.mid(gl + 1)));
                    }
                    if (!LogbuchAendern::uebernehmen(alle[i], neu, &fehler)) {
                        antwort(QStringLiteral("log_edit_err:%1;").arg(TciFeld::sicher(fehler, 200)));
                        return;
                    }
                } else {
                    alle.removeAt(i);
                }
                if (!LogbuchAendern::schreiben(pfad, alle, &fehler)) {
                    antwort(QStringLiteral("%1_err:%2;").arg(kopf, TciFeld::sicher(fehler, 200)));
                    return;
                }
                qCInfo(lcTci) << "TciServer:" << kopf << ruf << "von" << session->peer;
                antwort(QStringLiteral("%1_ok:%2;").arg(kopf, TciFeld::sicher(ruf)));
                emit logbuchGeaendert();
                return;
            }
        }

        // ── Ins Logbuch SEHEN (2026-10-04) ──────────────────────────────────
        //
        // Seit #184 kann die App loggen, aber nicht nachsehen. Das ist die
        // schlechtere Haelfte: ein Eintrag, der unbemerkt daneben ging, faellt
        // erst am Pult auf, und "hatte ich den schon?" ist die Frage, die in
        // den zwei Sekunden zwischen Rufzeichen und Anruf beantwortet werden
        // muss -- danach ist sie wertlos.
        //
        //     log_last:<n>;      -> log_qso_zeile:<nr>,<yyyymmdd>,<hhmmss>,
        //                              <ruf>,<band>,<mode>,<rst_s>,<rst_r>,
        //                              <freq mhz>,<submode>;
        //                           (die letzten zwei seit 2026-12-05, fuer
        //                           die Tabelle wie RotorLogbookPanel
        //                           m_recent: Freq mit drei Stellen, Mode =
        //                           Submode, wenn es einen gibt; freq leer
        //                           = unbekannt)
        //                           ... je Kontakt, juengster zuerst
        //                           log_last_ok:<anzahl>;
        //     log_dup:<ruf>;     -> log_dup_ok:<ruf>,<anzahl>,<yyyymmdd>,
        //                              <hhmmss>,<letztes band>,<letzter mode>,
        //                              <gleiches band 0|1>,<dupe 0|1>;
        //
        // WARUM DAS BAND NICHT MITGESCHICKT WIRD: `log_dup:` nimmt Band und
        // Betriebsart aus der aktiven Scheibe -- genau wie `log_qso:` es beim
        // Eintragen tut, und durch dieselbe Stelle. Sonst koennte die Antwort
        // "schon gearbeitet" auf ein Band beziehen, das das Geraet gar nicht
        // eingestellt hat.
        //
        // WARUM EINE OBERGRENZE: `log_last:100000` wuerde die Steuerleitung
        // mit Zeilen fuellen, hinter denen jede Bedienung wartet. 50 ist mehr,
        // als auf ein Telefon passt.
        //
        // Gelesen wird durch LogbuchRueckschau -- vom DATEIENDE, nicht ueber
        // die ganze Datei. Gemessen an Martins Logbuch (6,6 MB / 9271
        // Datensaetze): letzte 64 kB 0,04 ms gegen 4,1 ms fuer alles.
        {
            QString t = trimmed;
            const bool istLast =
                t.startsWith(QStringLiteral("log_last:"), Qt::CaseInsensitive);
            const bool istDup =
                t.startsWith(QStringLiteral("log_dup:"), Qt::CaseInsensitive);
            // log_seite:<ab>,<n>[,<suche>]; (2026-12-09) -- „Open logbook…"
            // der App: das GANZE Logbuch seitenweise, juengster zuerst.
            //   -> log_seite_zeile:<nr>,<yyyymmdd>,<hhmmss>,<ruf>,<band>,
            //          <mode>,<rst_s>,<rst_r>,<freq mhz>,<submode>;  je Kontakt
            //      log_seite_ok:<ab>,<anzahl>,<gesamt>;
            // Hoechstens 50 je Seite wie log_last; die Suche nur A-Z 0-9 /.
            const bool istSeite =
                t.startsWith(QStringLiteral("log_seite:"), Qt::CaseInsensitive);
            // log_stats; (2026-12-09) -- „Statistics in their own window…"
            // der App: LogbookStats::compute ueber das ganze Logbuch, wie
            // LogbookWindow::refreshStatsView (cty.dat aus dem
            // DxccColorProvider, eigenes Feld wie LogbookWindow::meinFeld).
            //   log_stats_kopf:<total>,<calls>,<confirmed>,<first yyyymmdd>,
            //       <last>,<7d>,<30d>,<365d>,<km>,<ruf>,<grey>,<greyJudged>;
            //   log_stats_band:<band>,<n>,<confirmed>;   je Band (Skalenfolge)
            //   log_stats_mode:<mode>,<n>,<confirmed>;   je Mode (haeufigste zuerst)
            //   log_stats_woche:<n0>,...,<n25>;          aelteste zuerst
            //   log_stats_land:<prefix>,<name>,<kont>,<n>,<confirmed>,<flagge>;
            //       die ersten 10 (Flagge wie LogbookStatsWidget: dxccFlagEmoji)
            //   log_stats_award:<dxccW>,<dxccTotal>,<dxccC>,<wasW>,<wasC>,
            //       <gridsW>,<gridsC>,<kontinente>,<cqZonen>;
            //   log_stats_dxccband:<band>,<worked>,<confirmed>;
            //   log_stats_ok:<laender gesamt>;
            // Gesperrt wie log_last; liest die Datei nur auf Anfrage.
            // log_export:<adif|csv>,<teil>; (2026-12-09) -- „Export ADIF…" /
            // „Export CSV…" der App: dieselbe Datei wie LogbookWindow::
            // exportAdif (AdifLog-Kopf + toAdifRecord) bzw. exportCsv
            // (AdifLog::toCsv), ungefiltert, juengster zuerst wie die
            // Tabelle. In Teilen zu 48 kB, Base64, weil die Steuerleitung
            // keine 6 MB am Stueck vertraegt -- die App holt Teil um Teil.
            //   -> log_export_teil:<art>,<teil>,<teile>,<kontakte>,<base64>;
            const bool istExport =
                t.startsWith(QStringLiteral("log_export:"), Qt::CaseInsensitive);
            // log_bilder:<seite>[,<filter>]; (2026-12-14) -- die weiteren
            // Seiten des Statistikdialogs (LogbookWindow, Seiten 1/2/4/5)
            // fuer die App, ueber das ganze Logbuch und mit denselben
            // Rechnungen (LogbuchBilder):
            //   bs[,<EU|NA|..|!EU>] -> log_bild_bs:<band>,<h0>,...,<h23>;
            //   rose  -> log_bild_rose:<s0>,...,<s35>,<ohneOrt>,<ausLand>;
            //   uhr   -> log_bild_uhr:<kont>,<h0>,...,<h23>;  je Kontinent
            //            log_bild_uhr_info:<gesamt>,<ohneZuordnung>;
            //   wand  -> log_bild_wand:<praefix>,<name>,<kont>,<qsos>,
            //                <bestaetigt 0|1>,<baender a/b/c>;  je Gebiet
            //            log_bild_wand_info:<gearbeitet>,<bestaetigt>,<gesamt>;
            //   immer zuletzt log_bilder_ok:<seite>;
            const bool istBilder =
                t.startsWith(QStringLiteral("log_bilder:"), Qt::CaseInsensitive);
            const bool istStats =
                t.compare(QStringLiteral("log_stats"), Qt::CaseInsensitive) == 0
                || t.compare(QStringLiteral("log_stats;"), Qt::CaseInsensitive) == 0
                || t.startsWith(QStringLiteral("log_stats:"), Qt::CaseInsensitive);
            if (istLast || istDup || istSeite || istStats || istExport || istBilder) {
                const QString art = istLast ? QStringLiteral("log_last")
                                  : istBilder ? QStringLiteral("log_bilder")
                                  : istSeite ? QStringLiteral("log_seite")
                                  : istStats ? QStringLiteral("log_stats")
                                  : istExport ? QStringLiteral("log_export")
                                            : QStringLiteral("log_dup");
                auto antwort = [&](const QString& zeile) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                                            zeile);
                };
                if (!session->authenticated) { return; }
                // Dieselbe Sperre wie beim Eintragen. Wer im Logbuch LESEN
                // darf, sieht jedes Rufzeichen, jede Zeit und jeden Standort
                // darin -- das ist nicht weniger heikel als anhaengen.
                if (giltAlsNetz(*session) && !remoteLogAllowed()) {
                    qCWarning(lcTci)
                        << "TciServer: Logbuch-Abfrage von" << session->peer
                        << "abgelehnt — Logbuch aus dem Netz ist abgeschaltet"
                        << "(TciAllowRemoteLog)";
                    antwort(QStringLiteral("%1_err:nicht freigegeben;").arg(art));
                    return;
                }

                if (istLast) {
                    constexpr int kMax = 50;
                    bool ok = false;
                    int n = t.mid(9).split(QLatin1Char(',')).value(0)
                                .trimmed().toInt(&ok);
                    if (!ok || n <= 0) { n = 10; }
                    n = qMin(n, kMax);

                    const QVector<LogEntry> l = LogbuchRueckschau::letzte(n);
                    for (int i = 0; i < l.size(); ++i) {
                        const LogEntry& e = l.at(i);
                        const QDateTime u = e.timeOn.toUTC();
                        antwort(QStringLiteral("log_qso_zeile:%1,%2,%3,%4,%5,%6,%7,%8,%9,%10;")
                                    .arg(i)
                                    .arg(u.isValid()
                                             ? u.toString(QStringLiteral("yyyyMMdd"))
                                             : QString())
                                    .arg(u.isValid()
                                             ? u.toString(QStringLiteral("hhmmss"))
                                             : QString())
                                    // Durch TciFeld::sicher: diese Felder
                                    // kommen aus der ADIF-Datei, in der
                                    // auch Einfuhren aus anderen
                                    // Programmen liegen.
                                    .arg(TciFeld::sicher(e.call),
                                         TciFeld::sicher(e.band),
                                         TciFeld::sicher(e.mode),
                                         TciFeld::sicher(e.rstSent),
                                         TciFeld::sicher(e.rstRcvd))
                                    .arg(e.freqMHz > 0.0
                                             ? QString::number(e.freqMHz, 'f', 6)
                                             : QString(),
                                         TciFeld::sicher(e.submode)));
                    }
                    antwort(QStringLiteral("log_last_ok:%1;").arg(l.size()));
                    return;
                }

                if (istExport) {
                    constexpr int kTeil = 48000;
                    QString rest = t.mid(11);
                    if (rest.endsWith(QLatin1Char(';'))) { rest.chop(1); }
                    const QStringList a = rest.split(QLatin1Char(','));
                    const QString was = a.value(0).trimmed().toLower();
                    const int teil = a.value(1).trimmed().toInt();
                    if (was != QStringLiteral("adif") && was != QStringLiteral("csv")
                        && was != QStringLiteral("cbr")) {
                        antwort(QStringLiteral("log_export_err:art unbekannt;"));
                        return;
                    }
                    const qint64 jetzt = QDateTime::currentMSecsSinceEpoch();
                    if (teil == 0 || m_exportArt != was || jetzt - m_exportMs > 60000) {
                        QVector<LogEntry> alle;
                        QFile f(LogbookDatei::pfad());
                        if (f.open(QIODevice::ReadOnly)) { alle = AdifLog::parse(f.readAll()); }
                        std::stable_sort(alle.begin(), alle.end(), [](const LogEntry& x, const LogEntry& y) {
                            if (x.timeOn.isValid() != y.timeOn.isValid()) { return x.timeOn.isValid(); }
                            return x.timeOn > y.timeOn;
                        });
                        QString text;
                        if (was == QStringLiteral("adif")) {
                            text = QStringLiteral("Longpath logbook\n<ADIF_VER:5>3.1.4 <PROGRAMID:8>Longpath <EOH>\n");
                            for (const LogEntry& e : alle) { text += e.toAdifRecord() + QLatin1Char('\n'); }
                        } else if (was == QStringLiteral("cbr")) {
                            // Wie exportCabrillo: eigenes Rufzeichen aus
                            // User/Callsign; Kontakte = geschriebene Zeilen.
                            int zeilen = 0;
                            text = AdifLog::toCabrillo(alle,
                                AppSettings::instance().value(QStringLiteral("User/Callsign"), QString{}).toString(),
                                &zeilen);
                            alle.resize(zeilen);
                        } else {
                            text = AdifLog::toCsv(alle);
                        }
                        m_exportDaten = text.toUtf8();
                        m_exportArt = was;
                        m_exportKontakte = static_cast<int>(alle.size());
                    }
                    m_exportMs = jetzt;
                    const int teile = qMax(1, static_cast<int>((m_exportDaten.size() + kTeil - 1) / kTeil));
                    if (teil < 0 || teil >= teile) {
                        antwort(QStringLiteral("log_export_err:teil ausserhalb;"));
                        return;
                    }
                    antwort(QStringLiteral("log_export_teil:%1,%2,%3,%4,%5;")
                                .arg(was).arg(teil).arg(teile).arg(m_exportKontakte)
                                .arg(QString::fromLatin1(m_exportDaten.mid(static_cast<qsizetype>(teil) * kTeil, kTeil).toBase64())));
                    return;
                }

                if (istBilder) {
                    const QStringList a = t.mid(11).chopped(t.endsWith(QLatin1Char(';')) ? 1 : 0)
                                              .split(QLatin1Char(','));
                    const QString seite = a.value(0).trimmed().toLower();
                    const QString filter = a.value(1).trimmed().toUpper();
                    QVector<LogEntry> alle;
                    {
                        QFile f(LogbookDatei::pfad());
                        if (f.open(QIODevice::ReadOnly)) { alle = AdifLog::parse(f.readAll()); }
                    }
                    const CtyDatParser* cty = nullptr;
                    if (m_model) {
                        if (DxccColorProvider* d = m_model->dxccColorProvider()) { cty = &d->ctyDat(); }
                    }
                    const auto reihe = [](const QVector<int>& v) {
                        QStringList z;
                        for (int n : v) { z << QString::number(n); }
                        return z.join(QLatin1Char(','));
                    };
                    if (seite == QLatin1String("bs")) {
                        // Derselbe Kontinentfilter wie m_bandStundeFilter.
                        auto nimm = [cty, filter](const LogEntry& e) {
                            if (filter.isEmpty() || !cty) { return true; }
                            const DxccEntity* d = cty->entityByPrefix(cty->resolvePrimaryPrefix(e.call));
                            if (!d) { return false; }
                            return filter == QLatin1String("!EU") ? d->continent != QLatin1String("EU")
                                                                  : d->continent == filter;
                        };
                        const LogbuchBilder::BandStunde b = LogbuchBilder::bandStunde(alle, nimm);
                        for (const QString& band : b.zeilen) {
                            antwort(QStringLiteral("log_bild_bs:%1,%2;")
                                        .arg(TciFeld::sicher(band), reihe(b.anzahl.value(band))));
                        }
                    } else if (seite == QLatin1String("rose")) {
                        // Eigenes Feld wie log_stats: juengster Eintrag mit Locator.
                        QVector<LogEntry> neu = alle;
                        std::stable_sort(neu.begin(), neu.end(), [](const LogEntry& x, const LogEntry& y) {
                            if (x.timeOn.isValid() != y.timeOn.isValid()) { return x.timeOn.isValid(); }
                            return x.timeOn > y.timeOn;
                        });
                        QString feld;
                        for (const LogEntry& e : neu) {
                            if (!e.mySotaRef.trimmed().isEmpty()) { continue; }
                            if (isValidGridSquare(e.myGridSquare.trimmed())) { feld = e.myGridSquare.trimmed(); break; }
                        }
                        if (feld.isEmpty()) {
                            feld = AppSettings::instance().value(QStringLiteral("StationGridSquare")).toString().trimmed();
                        }
                        const LogbuchBilder::Rose r = LogbuchBilder::rose(alle, cty, feld);
                        antwort(QStringLiteral("log_bild_rose:%1,%2,%3;")
                                    .arg(reihe(r.sektor)).arg(r.ohneOrt).arg(r.ausLand));
                    } else if (seite == QLatin1String("uhr")) {
                        const LogbuchBilder::KontinentUhr u = LogbuchBilder::kontinentUhr(alle, cty);
                        for (const QString& k : LogbuchBilder::KontinentUhr::kontinente()) {
                            antwort(QStringLiteral("log_bild_uhr:%1,%2;")
                                        .arg(k, reihe(u.anzahl.value(k, QVector<int>(24, 0)))));
                        }
                        antwort(QStringLiteral("log_bild_uhr_info:%1,%2;").arg(u.gesamt).arg(u.ohneZuordnung));
                    } else if (seite == QLatin1String("wand")) {
                        const LogbuchBilder::DxccWand w = LogbuchBilder::dxccWand(alle, cty);
                        for (const LogbuchBilder::DxccKachel& k : w.kacheln) {
                            QStringList bd;
                            for (const QString& b : LogbuchBilder::wandBaender()) {
                                if (k.baender.contains(b.toLower())) { bd << b; }
                            }
                            antwort(QStringLiteral("log_bild_wand:%1,%2,%3,%4,%5,%6;")
                                        .arg(TciFeld::sicher(k.praefix), TciFeld::sicher(k.name),
                                             TciFeld::sicher(k.kontinent))
                                        .arg(k.qsos).arg(k.bestaetigt ? 1 : 0)
                                        .arg(bd.join(QLatin1Char('/'))));
                        }
                        antwort(QStringLiteral("log_bild_wand_info:%1,%2,%3;")
                                    .arg(w.gearbeitet).arg(w.bestaetigt).arg(w.gesamt()));
                    }
                    antwort(QStringLiteral("log_bilder_ok:%1;").arg(TciFeld::sicher(seite)));
                    return;
                }

                if (istStats) {
                    QVector<LogEntry> alle;
                    {
                        QFile f(LogbookDatei::pfad());
                        if (f.open(QIODevice::ReadOnly)) { alle = AdifLog::parse(f.readAll()); }
                    }
                    std::stable_sort(alle.begin(), alle.end(), [](const LogEntry& x, const LogEntry& y) {
                        if (x.timeOn.isValid() != y.timeOn.isValid()) { return x.timeOn.isValid(); }
                        return x.timeOn > y.timeOn;
                    });
                    QString feld;
                    for (const LogEntry& e : alle) {
                        if (!e.mySotaRef.trimmed().isEmpty()) { continue; }
                        if (isValidGridSquare(e.myGridSquare.trimmed())) { feld = e.myGridSquare.trimmed(); break; }
                    }
                    if (feld.isEmpty()) {
                        feld = AppSettings::instance().value(QStringLiteral("StationGridSquare")).toString().trimmed();
                    }
                    const CtyDatParser* cty = nullptr;
                    if (m_model) {
                        if (DxccColorProvider* d = m_model->dxccColorProvider()) { cty = &d->ctyDat(); }
                    }
                    const LogbookStats s = LogbookStats::compute(alle, cty, QDateTime::currentDateTimeUtc(), feld);
                    const auto tag = [](const QDateTime& d) {
                        return d.isValid() ? d.toUTC().toString(QStringLiteral("yyyyMMdd")) : QString();
                    };
                    antwort(QStringLiteral("log_stats_kopf:%1,%2,%3,%4,%5,%6,%7,%8,%9,%10,%11,%12;")
                                .arg(s.total).arg(s.uniqueCalls).arg(s.confirmed)
                                .arg(tag(s.first), tag(s.last))
                                .arg(s.last7Days).arg(s.last30Days).arg(s.last365Days)
                                .arg(static_cast<int>(s.longestKm))
                                .arg(TciFeld::sicher(s.longestCall))
                                .arg(s.greyLine).arg(s.greyLineJudged));
                    for (const auto& b : s.byBand) {
                        antwort(QStringLiteral("log_stats_band:%1,%2,%3;").arg(TciFeld::sicher(b.key)).arg(b.count).arg(b.confirmed));
                    }
                    for (const auto& b : s.byMode) {
                        antwort(QStringLiteral("log_stats_mode:%1,%2,%3;").arg(TciFeld::sicher(b.key)).arg(b.count).arg(b.confirmed));
                    }
                    QStringList w;
                    for (int n : s.weekly) { w << QString::number(n); }
                    antwort(QStringLiteral("log_stats_woche:%1;").arg(w.join(QLatin1Char(','))));
                    for (int i = 0; i < qMin(10, static_cast<int>(s.countries.size())); ++i) {
                        const auto& c = s.countries.at(i);
                        antwort(QStringLiteral("log_stats_land:%1,%2,%3,%4,%5,%6;")
                                    .arg(TciFeld::sicher(c.prefix), TciFeld::sicher(c.name), TciFeld::sicher(c.continent))
                                    .arg(c.count).arg(c.confirmed)
                                    .arg(c.prefix.startsWith(QLatin1Char('#')) ? QString() : dxccFlagEmoji(c.prefix)));
                    }
                    antwort(QStringLiteral("log_stats_award:%1,%2,%3,%4,%5,%6,%7,%8,%9;")
                                .arg(s.dxccWorked).arg(s.dxccTotal).arg(s.dxccConfirmed)
                                .arg(s.wasWorked).arg(s.wasConfirmed)
                                .arg(s.gridsWorked).arg(s.gridsConfirmed)
                                .arg(s.continentsWorked).arg(s.cqZonesWorked));
                    for (const auto& b : s.dxccByBand) {
                        antwort(QStringLiteral("log_stats_dxccband:%1,%2,%3;").arg(TciFeld::sicher(b.band)).arg(b.worked).arg(b.confirmed));
                    }
                    antwort(QStringLiteral("log_stats_ok:%1;").arg(s.countries.size()));
                    return;
                }

                if (istSeite) {
                    const QStringList a = t.mid(10).chopped(t.endsWith(QLatin1Char(';')) ? 1 : 0)
                                              .split(QLatin1Char(','));
                    const int ab = qMax(0, a.value(0).trimmed().toInt());
                    int n = a.value(1).trimmed().toInt();
                    if (n <= 0) { n = 50; }
                    n = qMin(n, 50);
                    QString suche;
                    for (const QChar c : a.value(2).trimmed().toUpper()) {
                        if ((c >= QLatin1Char('A') && c <= QLatin1Char('Z'))
                            || (c >= QLatin1Char('0') && c <= QLatin1Char('9'))
                            || c == QLatin1Char('/')) { suche.append(c); }
                    }
                    suche.truncate(12);
                    int gesamt = 0;
                    const QVector<LogEntry> l = LogbuchRueckschau::seite(ab, n, suche, &gesamt);
                    for (int i = 0; i < l.size(); ++i) {
                        const LogEntry& e = l.at(i);
                        const QDateTime u = e.timeOn.toUTC();
                        antwort(QStringLiteral("log_seite_zeile:%1,%2,%3,%4,%5,%6,%7,%8,%9,%10;")
                                    .arg(ab + i)
                                    .arg(u.isValid() ? u.toString(QStringLiteral("yyyyMMdd")) : QString())
                                    .arg(u.isValid() ? u.toString(QStringLiteral("hhmmss")) : QString())
                                    .arg(TciFeld::sicher(e.call), TciFeld::sicher(e.band),
                                         TciFeld::sicher(e.mode), TciFeld::sicher(e.rstSent),
                                         TciFeld::sicher(e.rstRcvd))
                                    .arg(e.freqMHz > 0.0 ? QString::number(e.freqMHz, 'f', 6) : QString(),
                                         TciFeld::sicher(e.submode)));
                    }
                    antwort(QStringLiteral("log_seite_ok:%1,%2,%3;").arg(ab).arg(l.size()).arg(gesamt));
                    return;
                }

                const QString ruf =
                    t.mid(8).split(QLatin1Char(',')).value(0).trimmed().toUpper();
                if (ruf.isEmpty() || ruf.size() > 20) {
                    antwort(QStringLiteral("log_dup_err:rufzeichen fehlt;"));
                    return;
                }
                QString band, mode;
                bandUndModeDerScheibe(&band, &mode);
                const LogbuchRueckschau::Befund b =
                    LogbuchRueckschau::rueckschau(ruf, band, mode);
                const QDateTime u = b.zuletzt.toUTC();
                antwort(QStringLiteral("log_dup_ok:%1,%2,%3,%4,%5,%6,%7,%8;")
                            .arg(TciFeld::sicher(ruf))
                            .arg(b.anzahl)
                            .arg(u.isValid()
                                     ? u.toString(QStringLiteral("yyyyMMdd"))
                                     : QString())
                            .arg(u.isValid()
                                     ? u.toString(QStringLiteral("hhmmss"))
                                     : QString())
                            // Band und Mode kommen aus der ADIF-Datei.
                            .arg(TciFeld::sicher(b.letztesBand),
                                 TciFeld::sicher(b.letzterMode),
                                 b.gleichesBand ? QStringLiteral("1")
                                                : QStringLiteral("0"),
                                 b.gleicherMode ? QStringLiteral("1")
                                                : QStringLiteral("0")));
                return;
            }
        }

        // ── Spots im Bild (2026-10-05) ──────────────────────────────────────
        //
        // Longpath kennt Cluster, RBN, POTA und SpotCollector; die App zeigte
        // davon nichts. Auf dem Telefon ist genau das stark: Spot antippen,
        // abgestimmt.
        //
        //     spots:<rx>;  -> spot_zeile:<nr>,<hz>,<ruf>,<mode>,<quelle>,
        //                         <alter sek>,<#rrggbb>,<db>,<kommentar>,
        //                         <spotter>,<an mich 0|1>,<dt s>;
        //                         je Spot, nach Frequenz (Farbe seit
        //                         2026-12-04, dB und Kommentar seit 12-05,
        //                         DT seit 12-05: leer = nicht gemessen)
        //                     spots_ok:<anzahl>;
        //
        // EINMALIGE ABFRAGE, kein Abonnement. Ein Abonnement muesste beim
        // Drehen des Knopfes staendig neu entscheiden, was sichtbar ist, und
        // die Unterschiede dazwischen fuehren -- Deltas ueber einem
        // wandernden Fenster sind die Stelle, an der solche Dinge schieflaufen.
        // Die Seite fragt beim Oeffnen und danach alle paar Sekunden; das
        // kostet eine Zeile und kann nicht veralten.
        //
        // GEFILTERT WIRD AUF DEN SICHTBAREN AUSSCHNITT, und das ist kein
        // Schoenheitsfilter: die Filter des Spot-Hub-Dialogs (Band, Land,
        // Quelle) sitzen im DIALOG, nicht im Modell. Im Modell liegt alles,
        // und RBN allein liefert in einer guten Stunde Hunderte Meldungen.
        // Ungefiltert verstopfen die dieselbe Steuerleitung, die Frequenz,
        // Betriebsart und den Abbruch eines Sendewunsches traegt.
        //
        // Keine eigene Freigabe: anders als das Logbuch sind Spots keine
        // eigenen Daten, sondern das, was das halbe Band gerade meldet.
        {
            QString t = trimmed;
            if (t.startsWith(QStringLiteral("spots:"), Qt::CaseInsensitive)
                || t.compare(QStringLiteral("spots"), Qt::CaseInsensitive) == 0) {
                auto antwort = [&](const QString& zeile) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                                            zeile);
                };
                if (!session->authenticated) { return; }

                bool ok = false;
                const int rx = t.contains(QLatin1Char(':'))
                    ? t.section(QLatin1Char(':'), 1).split(QLatin1Char(','))
                          .value(0).trimmed().toInt(&ok)
                    : 0;
                const int empfaenger = ok ? rx : 0;

                SpotModel* modell = m_model ? m_model->spotModel() : nullptr;
                const QList<SliceModel*> sl =
                    m_model ? m_model->slices() : QList<SliceModel*>{};
                SliceModel* scheibe =
                    (empfaenger >= 0 && empfaenger < sl.size())
                        ? sl.at(empfaenger) : nullptr;
                if (!modell || !scheibe) {
                    // Kein Modell heisst nicht "keine Spots" -- es heisst,
                    // dass die Frage gerade nicht zu beantworten ist. Die
                    // Seite soll das unterscheiden koennen.
                    antwort(QStringLiteral("spots_err:kein empfaenger;"));
                    return;
                }

                const QVector<SpotAuswahl::Zeile> z = SpotAuswahl::sichtbare(
                    modell->spots(),
                    static_cast<qint64>(std::llround(scheibe->frequency())),
                    session->spectrumSpanGemeldetHz,
                    QDateTime::currentMSecsSinceEpoch());

                // "An mich" wie Ft8Applet (2026-12-05): steht das eigene
                // Rufzeichen als Wort in der Nachricht (auch in <...>), zeigt
                // die App die Zeile gruen und fett wie haengeAn. Entschieden
                // wird HIER, damit die Seite das Rufzeichen nicht kennen muss.
                const QString meinRuf = AppSettings::stationCallsign().toUpper();

                // Logbuch-Felder nachlesen, wenn sich die Datei geaendert
                // hat (2026-12-08, Feld 13).
                appGridsNachlesen();
                // Wie Ft8Applet::locatorAusNachricht: das letzte Wort,
                // zwei Buchstaben und zwei Ziffern.
                auto locatorAus = [](const QString& n) -> QString {
                    const QString l = n.simplified().section(QLatin1Char(' '), -1).toUpper();
                    if (l.size() != 4) { return {}; }
                    if (!l.at(0).isLetter() || !l.at(1).isLetter()) { return {}; }
                    if (!l.at(2).isDigit() || !l.at(3).isDigit()) { return {}; }
                    if (l == QStringLiteral("RR73")) { return {}; }   // Schlussgruss, kein Feld
                    return l;
                };
                // Wie Ft8Applet (kSendeTonSchluessel, 200..2800, Vorgabe 1500).
                int sendeTon = AppSettings::instance()
                                   .value(QStringLiteral("Ft8/SendeTonHz"), 1500).toInt();
                if (sendeTon < 200 || sendeTon > 2800) { sendeTon = 1500; }
                auto anMich = [&](const QString& kommentar) {
                    if (meinRuf.isEmpty()) { return false; }
                    const QStringList woerter = kommentar.toUpper().split(
                        QLatin1Char(' '), Qt::SkipEmptyParts);
                    for (QString w : woerter) {
                        if (w.size() >= 3 && w.startsWith(QLatin1Char('<'))
                            && w.endsWith(QLatin1Char('>'))) {
                            w = w.mid(1, w.size() - 2);
                        }
                        if (w == meinRuf) { return true; }
                    }
                    return false;
                };

                // Die Farbe, in der Longpath den Spot im Panadapter zeichnet
                // (2026-12-04, App "1:1 wie am Mac"). Dieselbe Reihenfolge wie
                // SpectrumWidget::drawSpotMarkers: Override -> DXCC -> Farbe
                // der Quelle -> Cyan. Die Seite kennt weder das eigene Log
                // noch cty.dat; ohne dieses Feld zeichnete sie jeden Spot in
                // einer Farbe, die es am Mac so nicht gibt.
                auto& einst = AppSettings::instance();
                const bool ueberschreiben =
                    einst.value(QStringLiteral("IsSpotsOverrideColorsEnabled"),
                                QStringLiteral("False")).toString()
                        == QStringLiteral("True");
                const QColor ueberFarbe(
                    einst.value(QStringLiteral("SpotsOverrideColor"),
                                QStringLiteral("#c2924f")).toString());
                DxccColorProvider* dxcc =
                    m_model ? m_model->dxccColorProvider() : nullptr;
                const QMap<int, SpotData>& alle = modell->spots();
                auto farbeVon = [&](const SpotAuswahl::Zeile& x) -> QString {
                    QColor col(0x00, 0xb4, 0xd8);  // default cyan
                    if (ueberschreiben && ueberFarbe.isValid()) {
                        col = ueberFarbe;
                    } else {
                        const auto it = alle.constFind(x.index);
                        QColor dx;
                        if (dxcc && dxcc->isEnabled() && it != alle.constEnd()
                            && !x.ruf.isEmpty() && x.hz > 0) {
                            dx = dxcc->colorForSpot(it->callsign,
                                                    x.hz / 1.0e6, it->mode);
                        }
                        if (dx.isValid()) {
                            col = dx;
                        } else if (it != alle.constEnd()
                                   && it->color.startsWith(QLatin1Char('#'))) {
                            const QColor q(it->color);
                            if (q.isValid()) { col = q; }
                        }
                    }
                    return col.name(QColor::HexRgb);
                };

                for (int i = 0; i < z.size(); ++i) {
                    const SpotAuswahl::Zeile& x = z.at(i);
                    // Die Felder durch TciFeld::sicher: `ruf`, `mode` und
                    // `quelle` kommen aus den Spotquellen, und eine davon
                    // ist ein Telnet-Strom von einem fremden Rechner im
                    // Internet. Ein Semikolon darin wuerde die Zeile
                    // vorzeitig beenden -- und was danach kommt, liest die
                    // Gegenseite als neuen Befehl.
                    // Felder 8 und 9 (2026-12-05): dB und Kommentar, wie das
                    // Ft8Applet sie zeigt ("UTC dB DT Freq Message"); bei
                    // einem eigenen Fund steht im Kommentar "FT8  <Nachricht>".
                    // dB leer = nicht gemessen (Cluster), nie eine erfundene 0.
                    const auto sp = alle.constFind(x.index);
                    const int snr = sp != alle.constEnd() ? sp->snrDb : kSpotKeinSnr;
                    const QString kommentar = sp != alle.constEnd()
                        ? sp->comment.simplified() : QString();
                    // Feld 10: der Spotter, fuer den Tooltip wie am Mac.
                    const QString spotter = sp != alle.constEnd()
                        ? sp->spotterCallsign.trimmed() : QString();
                    // Feld 12 (2026-12-05): DT wie in Ft8Applet::zeilentext
                    // (eine Nachkommastelle), leer, wenn ihn niemand misst.
                    const QString dt = (sp != alle.constEnd() && sp->dtGemessen)
                        ? QString::number(sp->dtSek, 'f', 1) : QString();
                    // Feld 13 (2026-12-08): neues Grossfeld wie
                    // Ft8Applet::Fundzeile::neuesGrid (Locator aus der
                    // Nachricht, nicht im Logbuch; ohne gelesenes Logbuch nie).
                    // Feld 14: der eigene Sendeton (Ft8/SendeTonHz) fuer die
                    // Sicht „My freq" -- je Zeile, damit eine aeltere Seite,
                    // die nur 12 Felder liest, nichts merkt.
                    const QString nachricht = kommentar.startsWith(QStringLiteral("FT"))
                        ? kommentar.section(QLatin1Char(' '), 1, -1, QString::SectionSkipEmpty)
                        : QString();
                    const QString loc = locatorAus(nachricht);
                    const bool neuesGrid = !m_appGrids.leer() && !loc.isEmpty()
                                           && m_appGrids.istNeu(loc);
                    // Feld 15 (2026-12-08): das Land des Absenders wie
                    // Ft8Applet::landFuer (cty.dat, bewusst NICHT an
                    // isEnabled() gebunden -- das ist der Farbschalter).
                    // Nur fuer eigene Funde mit Nachricht; sonst leer.
                    QString land;
                    if (dxcc && !nachricht.isEmpty() && !x.ruf.isEmpty()) {
                        const QString praefix =
                            dxcc->ctyDat().resolvePrimaryPrefix(x.ruf);
                        if (!praefix.isEmpty()) {
                            if (const DxccEntity* e =
                                    dxcc->ctyDat().entityByPrefix(praefix)) {
                                land = e->name;
                            }
                        }
                    }
                    antwort(QStringLiteral("spot_zeile:%1,%2,%3,%4,%5,%6,%7,%8,%9,%10,%11,%12,%13,%14,%15;")
                                .arg(i)
                                .arg(x.hz)
                                .arg(TciFeld::sicher(x.ruf),
                                     TciFeld::sicher(x.mode),
                                     TciFeld::sicher(x.quelle))
                                .arg(x.alterSek)
                                .arg(farbeVon(x),
                                     snr == kSpotKeinSnr ? QString()
                                                         : QString::number(snr),
                                     TciFeld::sicher(kommentar),
                                     TciFeld::sicher(spotter),
                                     anMich(kommentar) ? QStringLiteral("1")
                                                       : QStringLiteral("0"),
                                     dt)
                                .arg(neuesGrid ? QStringLiteral("1") : QStringLiteral("0"))
                                .arg(sendeTon)
                                .arg(TciFeld::sicher(land)));
                }
                antwort(QStringLiteral("spots_ok:%1;").arg(z.size()));
                return;
            }
        }

        // ── Die Spot List fuer die App (2026-12-08, Longpath-eigen) ─────────
        //
        //     spot_liste:<hoechstens>,<stand>;
        //         -> spot_lz:<Time>,<Freq kHz>,<DX Call>,<Comment>,<Spotter>,
        //                    <Band>,<Mode>,<Ref>,<Entity>,<Dist>,<Brg>,<Source>;
        //            je Zeile, neueste oben, dann spot_liste_ok:<stand>,<anzahl>;
        //         -> spot_liste_gleich:<stand>;  wenn sich nichts geaendert hat
        //     spot_liste_clear:;  -> spot_liste_ok:<stand>,0;
        //     spot_remove:<hz>,<ruf>;  -> spot_remove_ok:<entfernt>;
        //         (2026-12-09) „Remove Spot" aus dem Spot-Menue des
        //         Panadapters: SpotModel::removeSpot fuer den Spot mit
        //         diesem Rufzeichen auf dieser Frequenz (Hz wie spot_zeile
        //         Feld 2, gerundet wie SpotAuswahl) -- dasselbe wie
        //         spotRemoveRequested am Mac. Der Index aus SpotModel geht
        //         nie ueber die Leitung; spot_zeile Feld 1 ist nur die Reihe.
        //
        // `spots:` oben liefert die Marken im SICHTBAREN AUSSCHNITT aus
        // SpotModel. Die Spot List am Mac (SpotHubDialog) zeigt etwas anderes:
        // SpotTableModel, alle Baender, neueste oben, hoechstens 500 Zeilen.
        // Die Felder sind genau die DisplayRole-Texte des Modells, damit die
        // App nichts nachrechnet (Mode, Band, Dist, Brg kommen fertig).
        //
        // Der Stand ist ein Fingerabdruck (Zeilenzahl, erste und letzte
        // Zeile): SpotTableModel fuegt nur oben an und schneidet unten ab,
        // also aendert jede Aenderung ihn. Ist er gleich, kommt eine Zeile
        // statt bis zu 500 -- dieselbe Steuerleitung traegt Frequenz und
        // Sendeabbruch.
        //
        // Clear wie der Knopf unter der Spot List: SpotTableModel::clear(),
        // die Marken im Panadapter (SpotModel) bleiben.
        {
            const QString t = trimmed;
            const bool istListe = t.compare(QStringLiteral("spot_liste"), Qt::CaseInsensitive) == 0
                || t.startsWith(QStringLiteral("spot_liste:"), Qt::CaseInsensitive);
            const bool istLeeren = t.startsWith(QStringLiteral("spot_liste_clear"), Qt::CaseInsensitive);
            if (t.startsWith(QStringLiteral("spot_remove:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                SpotModel* modell = m_model ? m_model->spotModel() : nullptr;
                QString rest = t.mid(12);
                if (rest.endsWith(QLatin1Char(';'))) { rest.chop(1); }
                const qint64 hz = rest.section(QLatin1Char(','), 0, 0).trimmed().toLongLong();
                const QString ruf = rest.section(QLatin1Char(','), 1, 1).trimmed();
                QList<int> weg;
                if (modell && hz > 0 && !ruf.isEmpty()) {
                    const QMap<int, SpotData>& alle = modell->spots();
                    for (auto it = alle.constBegin(); it != alle.constEnd(); ++it) {
                        const SpotData& s = it.value();
                        const double mhz = (s.rxFreqMhz > 0.0) ? s.rxFreqMhz : s.txFreqMhz;
                        if (s.callsign.compare(ruf, Qt::CaseInsensitive) == 0
                            && static_cast<qint64>(std::llround(mhz * 1e6)) == hz) {
                            weg.append(it.key());
                        }
                    }
                }
                for (int i : weg) { modell->removeSpot(i); }
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("spot_remove_ok:%1;").arg(weg.size()));
                return;
            }
            if (istListe || istLeeren) {
                auto antwort = [&](const QString& zeile) {
                    session->sendQueue.push(TciSendQueue::Priority::Control, zeile);
                };
                if (!session->authenticated) { return; }
                SpotTableModel* tab = m_model ? m_model->spotTableModel() : nullptr;
                if (!tab) {
                    antwort(QStringLiteral("spot_liste_err:keine liste;"));
                    return;
                }
                auto text = [tab](int row, int col) {
                    return tab->data(tab->index(row, col), Qt::DisplayRole).toString();
                };
                auto stand = [&]() -> QString {
                    const int n = tab->rowCount();
                    QString f = QString::number(n);
                    for (int row : {0, n - 1}) {
                        if (row < 0 || row >= n) { continue; }
                        for (int col = 0; col < SpotTableModel::ColCount; ++col) {
                            f += QLatin1Char('|') + text(row, col);
                        }
                    }
                    return QString::number(qHash(f), 16);
                };
                if (istLeeren) {
                    qCInfo(lcTci) << "TciServer: Spot List geleert von" << session->peer;
                    tab->clear();
                    antwort(QStringLiteral("spot_liste_ok:%1,0;").arg(stand()));
                    return;
                }
                const QStringList felder = t.section(QLatin1Char(':'), 1).split(QLatin1Char(','));
                bool ok = false;
                int hoechstens = felder.value(0).trimmed().toInt(&ok);
                if (!ok || hoechstens <= 0 || hoechstens > 500) { hoechstens = 500; }
                const QString jetzt = stand();
                if (felder.value(1).trimmed() == jetzt) {
                    antwort(QStringLiteral("spot_liste_gleich:%1;").arg(jetzt));
                    return;
                }
                const int n = qMin(tab->rowCount(), hoechstens);
                for (int row = 0; row < n; ++row) {
                    QStringList z;
                    for (int col = 0; col < SpotTableModel::ColCount; ++col) {
                        z << TciFeld::sicher(text(row, col));
                    }
                    antwort(QStringLiteral("spot_lz:%1;").arg(z.join(QLatin1Char(','))));
                }
                antwort(QStringLiteral("spot_liste_ok:%1,%2;").arg(jetzt).arg(tab->rowCount()));
                return;
            }
        }

        // ── Speicherkanaele (2026-11-30, Longpath-eigen, fuer die App) ─────
        //
        //     memory_list:;           -> memory_zeile:<nr>,<hz>,<mode>,<name>; ...
        //                                memory_list_ok:<anzahl>;
        //     memory_recall:<trx>,<nr>; -> memory_recall_ok:<nr>;
        //                                oder memory_err:<grund>;
        //
        // Dieselben Zeilen wie die Flex-Bruecke (handfunke/flex-server), damit
        // die App beide gleich liest. Die Liste ist RadioModel::memories()
        // (memory.xml, Thetis MemoryList); `<nr>` ist die Zeile darin. Der
        // Abruf geht ueber RadioModel::recallMemory -- denselben Weg wie das
        // Speicherfenster am Mac (Thetis console.cs RecallMemory) --, auf die
        // AKTIVE Scheibe, wie dort.
        {
            const QString t = trimmed;
            const bool istListe =
                t.compare(QStringLiteral("memory_list"), Qt::CaseInsensitive) == 0
                || t.startsWith(QStringLiteral("memory_list:"), Qt::CaseInsensitive);
            const bool istAbruf =
                t.startsWith(QStringLiteral("memory_recall:"), Qt::CaseInsensitive);
            // Add/Copy/Delete wie die Knoepfe im Memories-Fenster
            // (MemoryDialog::addCurrent/copySelected/deleteSelected,
            // Thetis MemoryForm.cs). Gespeichert wird wie dort sofort
            // (RadioModel::saveMemories). Die Rueckfrage vor dem Loeschen
            // stellt die App, wie askOperator am Mac.
            //     memory_add:;        -> memory_add_ok:<nr>;
            //     memory_copy:<nr>;   -> memory_copy_ok:<neue nr>;
            //     memory_delete:<nr>; -> memory_delete_ok:<nr>;
            const bool istNeu =
                t.compare(QStringLiteral("memory_add"), Qt::CaseInsensitive) == 0
                || t.startsWith(QStringLiteral("memory_add:"), Qt::CaseInsensitive);
            const bool istKopie = t.startsWith(QStringLiteral("memory_copy:"), Qt::CaseInsensitive);
            const bool istWeg = t.startsWith(QStringLiteral("memory_delete:"), Qt::CaseInsensitive);
            if (istNeu || istKopie || istWeg) {
                auto antwort = [&](const QString& zeile) {
                    session->sendQueue.push(TciSendQueue::Priority::Control, zeile);
                };
                if (!session->authenticated) { return; }
                MemoryList* liste = m_model ? m_model->memories() : nullptr;
                if (!liste) {
                    antwort(QStringLiteral("memory_err:keine speicher;"));
                    return;
                }
                auto sichern = [&]() {
                    QString err;
                    if (!m_model->saveMemories(&err)) {
                        qCWarning(lcTci) << "TciServer: memory.xml nicht gespeichert:" << err;
                    }
                };
                if (istNeu) {
                    const int nr = liste->add(m_model->captureMemory());
                    sichern();
                    qCInfo(lcTci) << "TciServer: Speicher" << nr << "angelegt von" << session->peer;
                    antwort(QStringLiteral("memory_add_ok:%1;").arg(nr));
                    return;
                }
                const QString roh = t.section(QLatin1Char(':'), 1).split(QLatin1Char(',')).value(0).trimmed();
                bool ok = false;
                const int nr = roh.toInt(&ok);
                if (!ok || nr < 0 || nr >= liste->count()) {
                    antwort(QStringLiteral("memory_err:kein speicher %1;").arg(TciFeld::sicher(roh)));
                    return;
                }
                if (istKopie) {
                    const int neu = liste->add(liste->at(nr));
                    sichern();
                    antwort(QStringLiteral("memory_copy_ok:%1;").arg(neu));
                    return;
                }
                qCInfo(lcTci) << "TciServer: Speicher" << nr << "geloescht von" << session->peer;
                liste->removeAt(nr);
                sichern();
                antwort(QStringLiteral("memory_delete_ok:%1;").arg(nr));
                return;
            }
            if (istListe || istAbruf) {
                auto antwort = [&](const QString& zeile) {
                    session->sendQueue.push(TciSendQueue::Priority::Control, zeile);
                };
                if (!session->authenticated) { return; }
                MemoryList* liste = m_model ? m_model->memories() : nullptr;
                if (!liste) {
                    antwort(QStringLiteral("memory_err:keine speicher;"));
                    return;
                }
                if (istListe) {
                    int n = 0;
                    for (int i = 0; i < liste->count(); ++i) {
                        const MemoryRecord& r = liste->at(i);
                        const qint64 hz = qRound64(r.rxFreqMHz * 1.0e6);
                        if (hz <= 0) { continue; }
                        const QString mode = TciProtocol::tciModeForWire(
                            SliceModel::modeName(r.dspMode)).toLower();
                        antwort(QStringLiteral("memory_zeile:%1,%2,%3,%4;")
                                    .arg(i).arg(hz).arg(mode,
                                         TciFeld::sicher(r.name, 32)));
                        ++n;
                    }
                    antwort(QStringLiteral("memory_list_ok:%1;").arg(n));
                    return;
                }
                const QStringList felder =
                    t.section(QLatin1Char(':'), 1).split(QLatin1Char(','));
                bool ok = false;
                const int nr = felder.value(1).trimmed().toInt(&ok);
                if (!ok || nr < 0 || nr >= liste->count()) {
                    antwort(QStringLiteral("memory_err:kein speicher %1;")
                                .arg(TciFeld::sicher(felder.value(1).trimmed())));
                    return;
                }
                SliceModel* aktiv = m_model->activeSlice();
                if (!aktiv) {
                    antwort(QStringLiteral("memory_err:keine aktive scheibe;"));
                    return;
                }
                if (aktiv->locked()) {
                    antwort(QStringLiteral("memory_err:gesperrt;"));
                    return;
                }
                qCInfo(lcTci) << "TciServer: Speicher" << nr << "von" << session->peer;
                m_model->recallMemory(liste->at(nr));
                antwort(QStringLiteral("memory_recall_ok:%1;").arg(nr));
                return;
            }
        }

        // ── Der Rotor (2026-10-05) ──────────────────────────────────────────
        //
        //     rotor:;           -> rotor_ist:<grad>,<zustand>,<frisch 0|1>,<beschreibung>,<letzter fehler>;
        //
        // `<zustand>` ist ein NAME, keine Zahl: getrennt, verbindet, bereit,
        // dreht, fehler. Vorher stand dort die Nummer aus
        // RotorController::State, und damit kannten zwei Stellen dieselbe
        // Zaehlung -- die Aufzaehlung hier und `rotor.js` am Telefon. Wer
        // einen Zustand in die Mitte der Aufzaehlung einfuegt, verschiebt
        // alle darueber, und das Telefon meldet dann "dreht", wo "fehler"
        // steht. Am anderen Ende haengt ein Mast; ein Name, den die
        // Gegenseite nicht kennt, ist sichtbar falsch, eine verschobene
        // Nummer nicht.
        //     rotor_to:<grad>;  -> rotor_ok:<grad>;   oder rotor_err:<grund>;
        //     rotor_stop:;      -> rotor_ok:stop;     oder rotor_err:<grund>;
        //
        // ABFRAGEN darf jeder angemeldete Client. DREHEN nur, wenn
        // TciAllowRemoteRotor ausdruecklich auf True steht -- ab Werk nicht.
        // Am anderen Ende haengt ein Mast mit Kabeln daran, und er dreht
        // minutenlang ohne weiteres Zutun.
        //
        // `frisch` ist kein Beiwerk: der Rotor ist langsame Mechanik am Ende
        // eines Drahtes. Eine Nadel, die eine alte Stellung zeigt, ohne das
        // zu sagen, ist schlimmer als eine, die nichts zeigt (so steht es
        // schon im Kopf von RotorController.h). Die Seite bekommt beides und
        // kann es unterscheiden.
        //
        // Erreicht wird der Rotor ueber RadioModel::rotor() -- eine
        // Registrierung, kein Besitz. Angelegt wird er weiter im Fenster;
        // der Netzdienst greift nur nicht hinein.
        // ── Peilung zu einem Rufzeichen (2026-11-26) ────────────────────────
        //
        //     rotor_peilung:<ruf oder locator>;
        //       -> rotor_peilung:<RUF>,<kurz>,<km>,<land>,<lang>,<kurzFrei>,<langFrei>,<quelle>;
        //       oder rotor_peilung_err:<RUF>,<grund>;
        //
        // `<quelle>` (seit 2026-11-27, angehaengt -- aeltere Seiten lesen nur
        // die ersten sieben Felder): `land` = Mitte der DXCC-Einheit (grob),
        // `locator` = der genannte Locator selbst (genau; `<land>` ist dann
        // leer). Die App sagt damit, wie weit sie der Zahl trauen kann.
        //
        // Fuer die FT8-Liste der App: Station antippen, Richtung sehen. Die
        // Rechnung ist die des Rotor-Felds am Mac (RufPeilung, cty.dat, Mitte
        // des Landes). Diese Abfrage DREHT NICHTS -- gedreht wird weiter nur
        // ueber `rotor_to:` mit seiner Freigabe. Darum genuegt hier die
        // Anmeldung, wie beim Abfragen der Rotorstellung.
        //
        // `kurzFrei`/`langFrei` sagen, ob der eingestellte Drehbereich den Weg
        // erlaubt (RotorController::zielErlaubt). An der Station ist der Osten
        // durch einen Berg verstellt; nach Japan geht es nur ueber den langen
        // Weg, und die App soll das zeigen, bevor jemand drueckt. Ohne Rotor
        // sind beide 0 -- es gibt dann nichts zu drehen.
        // ── „worked"-Zeile des Rotor/Log-Panels (2026-12-08) ───────────────
        //
        //     log_worked:<ruf>;  -> log_worked_ist:<ruf>,<land bekannt 0/1>,
        //                             <neues Land 0/1>,<neues Band 0/1>,
        //                             <neuer Mode 0/1>,<anzahl>,<zuletzt
        //                             yyyy-MM-dd>,<land>,<flagge>;
        //
        // Dieselbe Rechnung wie RotorLogbookPanel::updateWorkedLine
        // (WorkedBefore::lookup auf Band und Betriebsart der aktiven
        // Scheibe); die App setzt daraus denselben Satz zusammen
        // („NEW DXCC", „new band for Japan", „worked 3×, last …"). Als
        // Einzelfelder, weil das Komma in „worked 3×, last …" sonst ein
        // Trennzeichen waere. Die Flagge (updateFlagFor, Emoji aus dem
        // DXCC-Prefix) steht vor der Stationszeile. Nur lesen.
        {
            const QString t = trimmed;
            if (t.startsWith(QStringLiteral("log_worked:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                const QString ruf = t.mid(11).split(QLatin1Char(',')).value(0).trimmed().toUpper();
                if (ruf.isEmpty() || ruf.size() > 20 || !m_workedQuelle) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("log_worked_err:%1;")
                            .arg(m_workedQuelle ? QStringLiteral("rufzeichen fehlt")
                                                : QStringLiteral("kein logbuch")));
                    return;
                }
                const auto [w, flagge] = m_workedQuelle(ruf);
                const auto b01 = [](bool b) { return b ? QStringLiteral("1") : QStringLiteral("0"); };
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("log_worked_ist:%1,%2,%3,%4,%5,%6,%7,%8,%9;")
                        .arg(TciFeld::sicher(ruf), b01(w.knownEntity), b01(w.newEntity),
                             b01(w.newBand), b01(w.newMode), QString::number(w.timesWorked),
                             w.lastWorked.isValid()
                                 ? w.lastWorked.toString(QStringLiteral("yyyy-MM-dd")) : QString(),
                             TciFeld::sicher(w.entity, 80), TciFeld::sicher(flagge, 8)));
                return;
            }
        }

        // ── QRZ-Stationszeile des Rotor/Log-Panels (2026-12-08) ────────────
        //
        //     log_qrz:<ruf>;  -> log_qrz_ist:<ruf>,<stationszeile>,<locator>,<foto>;
        //
        // Die Zeile wie RotorLogbookPanel::stationText („Name · Land · km"),
        // aber NUR aus dem, was Longpath schon weiss (QRZ-Cache der Sitzung).
        // Es wird nichts bei QRZ abgefragt -- das Abo zahlt je Abfrage, und
        // abgefragt wird an einer Stelle (RufzeichenAuskunft.h). Leere
        // Felder: unbekannt.
        {
            const QString t = trimmed;
            if (t.startsWith(QStringLiteral("log_qrz:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                const QString ruf = t.mid(8).split(QLatin1Char(',')).value(0).trimmed().toUpper();
                if (ruf.isEmpty() || ruf.size() > 20 || !m_qrzQuelle) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("log_qrz_err:%1;")
                            .arg(m_qrzQuelle ? QStringLiteral("rufzeichen fehlt")
                                             : QStringLiteral("kein logbuch")));
                    return;
                }
                const auto [zeile, loc] = m_qrzQuelle(ruf);
                QString foto = m_qrzFotoQuelle ? m_qrzFotoQuelle(ruf).trimmed() : QString();
                if (!foto.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive) || foto.size() > 300
                    || foto.contains(QLatin1Char(',')) || foto.contains(QLatin1Char(';'))
                    || foto.contains(QLatin1Char('\n')) || foto.contains(QLatin1Char('\r'))
                    || foto.contains(QLatin1Char(' '))) {
                    foto.clear();
                }
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("log_qrz_ist:%1,%2,%3,%4;")
                        .arg(TciFeld::sicher(ruf), TciFeld::sicher(zeile, 160),
                             TciFeld::sicher(loc, 10), foto));
                return;
            }
        }

        // ── TX Audio Check fuer die App (2026-12-13) ────────────────────────
        //
        //     tx_audio_check:1;  /  tx_audio_check:0;
        //  -> tx_audio_check_ist:<0|1>,<grund%>;   (grund leer = in Ordnung)
        //
        // Sendet nie: laeuft die Sendekette ohne Senden und sperrt jedes Tasten.
        {
            const QString t = trimmed;
            if (t.startsWith(QStringLiteral("tx_audio_check:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                TxAudioCheck* c = m_model ? m_model->txAudioCheck() : nullptr;
                QString grund;
                const bool an = t.mid(15).startsWith(QLatin1Char('1'));
                if (c == nullptr) { grund = QStringLiteral("no transmit channel"); }
                else if (an) { grund = c->starten(); }
                else { c->beenden(); }
                const bool laeuft = c && c->laeuft();
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("tx_audio_check_ist:%1,%2;").arg(laeuft ? 1 : 0)
                        .arg(QString::fromLatin1(QUrl::toPercentEncoding(grund))));
                return;
            }
        }

        // ── Audio Chain fuer die App (2026-12-13) ───────────────────────────
        //
        //     audio_chain:;  -> audio_chain_ist:<lage>,<mic>,<eq>,<lvlr>,<cfc>,<comp>,<alc>,<flex>;
        //
        // lage: 0 kein eigener Sendekanal (Flex), 1 Ruhe, 2 sendet, 3 TX Audio
        // Check laeuft. Je Stufe
        // dB mit einer Stelle, „off“ (Stufe aus) oder leer. Nur lesen.
        {
            const QString t = trimmed;
            if (t.startsWith(QStringLiteral("audio_chain:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                const AudioChainStand st = AudioChainStand::lies(m_model.data());
                QStringList f;
                f << QString::number(st.lage == AudioChainStand::Lage::KeinKanal ? 0
                                     : st.lage == AudioChainStand::Lage::Ruhe ? 1
                                     : st.lage == AudioChainStand::Lage::Sendet ? 2 : 3);
                for (int i = 0; i < AudioChainStand::kStufen; ++i) {
                    const double v = st.db[size_t(i)];
                    f << (st.aus[size_t(i)] ? QStringLiteral("off")
                          : std::isfinite(v) ? QString::number(v, 'f', 1) : QString());
                }
                f << (st.flex ? QStringLiteral("flex") : QString());   // 8. Feld (2026-12-13)
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("audio_chain_ist:") + f.join(QLatin1Char(',')) + QLatin1Char(';'));
                return;
            }
        }

        // ── Zero beat fuer die App (2026-12-13) ─────────────────────────────
        //
        //     zero_beat:<trx>;  -> spaeter zero_beat_ok:<trx>,<gefunden 0/1>,<hz>;
        //                       -> sofort  zero_beat_err:<trx>,<grund%>;
        //
        // Wie DSP > Zero beat am Mac: misst 0,85 s Ton und verschiebt die
        // Scheibe (oder die RIT, Setup "Zero Beat -  RIT"). Sendet nichts.
        {
            const QString t = trimmed;
            if (t.startsWith(QStringLiteral("zero_beat:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                const auto pk = [](const QString& s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); };
                bool ok = false;
                const int rx = t.section(QLatin1Char(':'), 1).remove(QLatin1Char(';'))
                                   .split(QLatin1Char(',')).value(0).trimmed().toInt(&ok);
                const int trx = ok ? rx : 0;
                const QList<SliceModel*> sl = m_model ? m_model->slices() : QList<SliceModel*>{};
                SliceModel* scheibe = (trx >= 0 && trx < sl.size()) ? sl.at(trx) : nullptr;
                ZeroBeatService* zb = m_model ? m_model->zeroBeat() : nullptr;
                const QString grund = (zb == nullptr || scheibe == nullptr)
                                          ? QStringLiteral("No receiver")
                                          : zb->request(scheibe);
                if (!grund.isEmpty()) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("zero_beat_err:%1,").arg(trx) + pk(grund) + QLatin1Char(';'));
                    return;
                }
                m_zeroBeatTrx = trx;
                return;
            }
        }

        // ── Support Bundle fuer die App (2026-12-13) ────────────────────────
        //
        //     support_bundle:;  -> support_bundle_ok:<datei%>,<ordner%>;
        //                       -> support_bundle_err:<grund%>;
        //
        // Wie Help > Support Bundle... > Create: dasselbe Paket (Einstellungen
        // bereinigt), am Mac abgelegt. Nur der Name geht zurueck, die Datei
        // bleibt am Mac. Hoechstens eines je 30 s.
        {
            const QString t = trimmed;
            if (t.startsWith(QStringLiteral("support_bundle:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                const auto pk = [](const QString& s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); };
                const qint64 jetzt = QDateTime::currentMSecsSinceEpoch();
                if (m_letztesBuendel > 0 && jetzt - m_letztesBuendel < 30000) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("support_bundle_err:") + pk(QStringLiteral("just made one, wait 30 s")) + QLatin1Char(';'));
                    return;
                }
                m_letztesBuendel = jetzt;
                const QString pfad = SupportBundle::createBundle(m_model);
                if (pfad.isEmpty() || !QFileInfo::exists(pfad)) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("support_bundle_err:") + pk(QStringLiteral("could not create the bundle")) + QLatin1Char(';'));
                    return;
                }
                const QFileInfo fi(pfad);
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("support_bundle_ok:") + pk(fi.fileName()) + QLatin1Char(',')
                        + pk(QDir::toNativeSeparators(fi.absolutePath())) + QLatin1Char(';'));
                return;
            }
        }

        // ── FT8-Statuszeile (2026-12-08) ───────────────────────────────────
        //
        //     ft8_status:;  -> ft8_status_ist:<text>,<wasserfall 0/1>,<passes>;
        //     ft8_durchgaenge:<1..3>;  -> stellt „Passes", Antwort wie oben
        //
        // Der Text, den Ft8Applet oben im Kopf zeigt, uebersetzt wie dort
        // („hört", „dial is on the FT8 frequency ..."). Nur lesen.
        {
            const QString t = trimmed;
            const bool setzen = t.startsWith(QStringLiteral("ft8_durchgaenge:"), Qt::CaseInsensitive);
            if (setzen
                || t.compare(QStringLiteral("ft8_status"), Qt::CaseInsensitive) == 0
                || t.startsWith(QStringLiteral("ft8_status:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                if (setzen) {
                    bool ok = false;
                    const int n = t.mid(16).trimmed().toInt(&ok);
                    if (ok) {
                        const int k = std::clamp(n, 1, 3);
                        if (m_ft8DurchgaengeZiel) { m_ft8DurchgaengeZiel(k); }
                        else {
                            AppSettings::instance().setValue(QStringLiteral("Ft8/Durchgaenge"),
                                                             QString::number(k));
                        }
                    }
                }
                const QString text = m_ft8StatusQuelle ? m_ft8StatusQuelle() : QString();
                // Feld 2: ob das FT8-Fenster seinen Wasserfall zeigt
                // (Ft8/Wasserfall, Vorgabe an wie Ft8Applet).
                const bool wf = AppSettings::instance()
                                    .value(QStringLiteral("Ft8/Wasserfall"), QStringLiteral("True"))
                                    .toString() == QStringLiteral("True");
                // Feld 3: „Passes" (Ft8/Durchgaenge, 1..3, Vorgabe 2).
                const int durch = std::clamp(AppSettings::instance()
                                                 .value(QStringLiteral("Ft8/Durchgaenge"), QStringLiteral("2"))
                                                 .toInt(), 1, 3);
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("ft8_status_ist:%1,%2,%3;")
                        .arg(TciFeld::sicher(text, 160), wf ? QStringLiteral("1") : QStringLiteral("0"),
                             QString::number(durch)));
                return;
            }
        }

        // ── CW-/RTTY-Dekoder abonnieren (2026-12-12) ───────────────────────
        //
        //     dekoder:1;  -> dekoder_vorrat:cw,<text>; dekoder_vorrat:rtty,<text>;
        //                    und die letzten dekoder_status:, dann laufend
        //                    dekoder_text:<art>,<text>; / dekoder_status:<art>,<text>;
        //     dekoder:0;  -> abbestellen
        //
        // <text> prozentkodiert (UTF-8), weil Dekodertext Komma und
        // Semikolon enthalten kann. Nur lesen.
        {
            const QString t = trimmed;
            if (t.startsWith(QStringLiteral("dekoder:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                const bool an = t.mid(8).trimmed() != QStringLiteral("0");
                const bool neu = an && !session->dekoderAbo;
                session->dekoderAbo = an;
                if (neu) {
                    // psk/aprs/sstv seit 2026-12-13 (aprs und sstv haben nur
                    // eine Statuszeile, ihr Inhalt folgt als aprs_rahmen:/sstv_bild:),
                    // asr (die Mitschrift des Transcript-Panels) seit 2026-12-14.
                    for (const QString& art : {QStringLiteral("cw"), QStringLiteral("rtty"),
                                               QStringLiteral("psk"), QStringLiteral("aprs"),
                                               QStringLiteral("sstv"), QStringLiteral("asr")}) {
                        if (art == QStringLiteral("cw") || art == QStringLiteral("rtty")
                            || m_dekoderVorrat.contains(art)) {
                            session->sendQueue.push(TciSendQueue::Priority::Control,
                                QStringLiteral("dekoder_vorrat:%1,%2;").arg(art,
                                    QString::fromLatin1(QUrl::toPercentEncoding(m_dekoderVorrat.value(art)))));
                        }
                        if (m_dekoderStatus.contains(art)) {
                            session->sendQueue.push(TciSendQueue::Priority::Control,
                                QStringLiteral("dekoder_status:%1,%2;").arg(art,
                                    QString::fromLatin1(QUrl::toPercentEncoding(m_dekoderStatus.value(art)))));
                        }
                    }
                    if (m_asrSchalter >= 0) {
                        session->sendQueue.push(TciSendQueue::Priority::Control,
                            QStringLiteral("asr_ist:%1;").arg(m_asrSchalter));
                    }
                    if (m_cpuProzent >= 0) {
                        session->sendQueue.push(TciSendQueue::Priority::Control,
                            QStringLiteral("cpu_ist:%1;").arg(m_cpuProzent));
                    }
                    if (m_warnGemeldet) {
                        session->sendQueue.push(TciSendQueue::Priority::Control, warnZeile());
                    }
                    for (const QString& z : std::as_const(m_aprsRahmen)) {
                        session->sendQueue.push(TciSendQueue::Priority::Control, z);
                    }
                    for (const QString& z : std::as_const(m_sstvBilder)) {
                        session->sendQueue.push(TciSendQueue::Priority::Control, z);
                    }
                }
                return;
            }
        }

        // ── FT8 Slots abonnieren (2026-12-13), nur lesen ───────────────────
        //
        //     ft8_plaetze:1;  -> der letzte Stand, dann jeder neue
        //     ft8_plaetze:0;  -> abbestellen
        {
            const QString t = trimmed;
            if (t.startsWith(QStringLiteral("ft8_plaetze:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                const bool an = t.mid(12).trimmed() != QStringLiteral("0");
                const bool neu = an && !session->ft8PlaetzeAbo;
                session->ft8PlaetzeAbo = an;
                if (neu) {
                    const QStringList z = m_ft8Plaetze.isEmpty()
                        ? ft8PlaetzeZeilen(Ft8PlaetzeStand{}) : m_ft8Plaetze;
                    for (const QString& zeile : z) {
                        session->sendQueue.push(TciSendQueue::Priority::Control, zeile);
                    }
                }
                return;
            }
        }

        // ── FT8-Funde abonnieren (2026-12-08) ──────────────────────────────
        //
        //     ft8_fund:1;  -> erst der Vorrat (bis 400 Zeilen), dann jede
        //                     neue Dekodierung als ft8_fund:...;
        //     ft8_fund:0;  -> abbestellen
        //
        // Siehe TciServer::ft8FundZeile. Nur lesen.
        {
            const QString t = trimmed;
            if (t.startsWith(QStringLiteral("ft8_fund:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                const bool an = t.mid(9).trimmed() != QStringLiteral("0");
                const bool neu = an && !session->ft8FundAbo;
                session->ft8FundAbo = an;
                if (neu) {
                    for (const QString& z : std::as_const(m_ft8Funde)) {
                        session->sendQueue.push(TciSendQueue::Priority::Control, z);
                    }
                }
                return;
            }
        }

        // ── „Also": FT8 auf weiteren Baendern (2026-12-15) ─────────────────
        //
        //     ft8_also:;            -> ft8_also_ist:<plaetze>,<kann 0|1>,<hz0>,<hz1>,<hz2>,<wahl>;
        //     ft8_also:<platz>,<hz>; wie die Auswahl „Also" im FT8-Applet
        //                           (0 schaltet ab), danach _ist
        //
        // wahl: die Anrufstellen der Baender, die in Frage kommen, mit „|"
        // getrennt (ohne das Hauptband). Ob gesetzt wird, entscheidet das
        // Applet (Hauptband, doppelt belegt, Geraet ohne Scheibe).
        {
            const QString t = trimmed;
            if (t.startsWith(QStringLiteral("ft8_also:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                const QStringList f = t.mid(9).split(QLatin1Char(','), Qt::SkipEmptyParts);
                if (f.size() == 2) {
                    bool okP = false;
                    bool okH = false;
                    const int platz = f.at(0).trimmed().toInt(&okP);
                    const double hz = f.at(1).trimmed().toDouble(&okH);
                    if (okP && okH && platz >= 0 && platz < 3 && hz >= 0.0 && hz < 1.0e9) {
                        emit ft8AlsoGewuenscht(platz, hz);
                    }
                }
                if (m_ft8AlsoQuelle) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("ft8_also_ist:%1;").arg(m_ft8AlsoQuelle()));
                }
                return;
            }
        }

        // ── WSPR-Funde abonnieren (2026-12-13) ─────────────────────────────
        //
        //     wspr_fund:1;  -> Statuszeile, der Vorrat, dann jedes Fenster
        //     wspr_fund:0;  -> abbestellen
        //
        // Siehe TciServer::meldeWsprFenster. Nur lesen.
        {
            const QString t = trimmed;
            if (t.startsWith(QStringLiteral("wspr_fund:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                const bool an = t.mid(10).trimmed() != QStringLiteral("0");
                const bool neu = an && !session->wsprFundAbo;
                session->wsprFundAbo = an;
                if (neu) {
                    if (!m_wsprStatus.isEmpty()) {
                        session->sendQueue.push(TciSendQueue::Priority::Control,
                            QStringLiteral("wspr_status:%1;").arg(QString::fromLatin1(QUrl::toPercentEncoding(m_wsprStatus))));
                    }
                    for (const QString& z : std::as_const(m_wsprFunde)) {
                        session->sendQueue.push(TciSendQueue::Priority::Control, z);
                    }
                }
                return;
            }
        }

        // ── Spot-Quellen wie die Reiter des Spot Hub (2026-12-13) ──────────
        //
        //     spot_quellen:;        -> je Quelle spot_quelle:<id>,<an 0|1>,<detail%>;
        //                              dann spot_quellen_ok:;
        //     spot_quelle:<id>,<1|0>;  Connect/Start bzw. Disconnect/Stop mit den
        //                              gespeicherten Einstellungen, wie die Knoepfe
        //                              (Werte wie RadioModel::restoreSpotClientAutoStartState),
        //                              danach wieder die Liste.
        // ids: cluster rbn wsjtx spotcollector pota sota freedv psk. FreeDV und PSK
        // brauchen die Stationsangaben -- die bleiben am Mac (nur Zustand).
        {
            const QString t = trimmed;
            const bool liste = t.compare(QStringLiteral("spot_quellen"), Qt::CaseInsensitive) == 0
                || t.startsWith(QStringLiteral("spot_quellen:"), Qt::CaseInsensitive);
            const bool schalten = t.startsWith(QStringLiteral("spot_quelle:"), Qt::CaseInsensitive);
            if (liste || schalten) {
                if (!session->authenticated) { return; }
                RadioModel* m = m_model.data();
                auto& st = AppSettings::instance();
                const auto wert = [&st](const char* k, const QVariant& v) { return st.value(QLatin1String(k), v); };
                const auto ruf = [&st](const char* k) {
                    QString v = st.value(QLatin1String(k)).toString();
                    return v.isEmpty() ? st.value(QStringLiteral("User/Callsign")).toString() : v;
                };
                if (schalten && m) {
                    const QStringList a = t.mid(12).split(QLatin1Char(','));
                    const QString id = a.value(0).trimmed().toLower();
                    const bool an = a.value(1).trimmed() != QStringLiteral("0");
                    // Im Faden des Clients, wie die queued Knopf-Signale.
                    if (id == QStringLiteral("cluster") || id == QStringLiteral("rbn")) {
                        DxClusterClient* c = id == QStringLiteral("cluster") ? m->dxCluster() : m->rbn();
                        const bool cl = id == QStringLiteral("cluster");
                        const QString host = wert(cl ? "DxClusterHost" : "RbnHost",
                            cl ? QStringLiteral("dxc.nc7j.com") : QStringLiteral("telnet.reversebeacon.net")).toString();
                        const quint16 port = quint16(wert(cl ? "DxClusterPort" : "RbnPort", cl ? 7300 : 7000).toInt());
                        const QString call = ruf(cl ? "DxClusterCallsign" : "RbnCallsign");
                        if (c && (!an || !call.isEmpty())) {
                            QMetaObject::invokeMethod(c, [c, an, host, port, call]() {
                                if (an) { if (!c->isConnected()) { c->connectToCluster(host, port, call); } }
                                else { c->disconnect(); }
                            });
                        }
                    } else if (id == QStringLiteral("wsjtx") && m->wsjtx()) {
                        WsjtxClient* c = m->wsjtx();
                        const QString adr = wert("WsjtxAddress", QStringLiteral("224.0.0.1")).toString();
                        const quint16 port = quint16(wert("WsjtxPort", 2237).toInt());
                        QMetaObject::invokeMethod(c, [c, an, adr, port]() {
                            if (an) { if (!c->isListening()) { c->startListening(adr, port); } } else { c->stopListening(); }
                        });
                    } else if (id == QStringLiteral("spotcollector") && m->spotCollector()) {
                        SpotCollectorClient* c = m->spotCollector();
                        const quint16 port = quint16(wert("SpotCollectorPort", 9999).toInt());
                        QMetaObject::invokeMethod(c, [c, an, port]() {
                            if (an) { if (!c->isListening()) { c->startListening(port); } } else { c->stopListening(); }
                        });
                    } else if (id == QStringLiteral("pota") && m->pota()) {
                        PotaClient* c = m->pota();
                        const int iv = wert("PotaPollInterval", 30).toInt();
                        QMetaObject::invokeMethod(c, [c, an, iv]() {
                            if (an) { if (!c->isPolling()) { c->startPolling(iv); } } else { c->stopPolling(); }
                        });
                    } else if (id == QStringLiteral("sota") && m->sota()) {
                        SotaClient* c = m->sota();
                        const int iv = wert("SotaPollInterval", 60).toInt();
                        QMetaObject::invokeMethod(c, [c, an, iv]() {
                            if (an) { if (!c->isPolling()) { c->startPolling(iv); } } else { c->stopPolling(); }
                        });
                    }
                }
                // Die Liste -- nach dem Schalten kurz warten, bis der Client
                // seinen Zustand gesetzt hat (TCP-Anmeldung meldet spaeter).
                std::weak_ptr<TciClientSession> schwach = session;
                const auto melden = [this, schwach]() {
                    const std::shared_ptr<TciClientSession> wer = schwach.lock();
                    if (!wer) { return; }
                    RadioModel* m = m_model.data();
                    auto& st = AppSettings::instance();
                    const auto pk = [](const QString& x) { return QString::fromLatin1(QUrl::toPercentEncoding(x)); };
                    const auto zeile = [&](const char* id, bool da, bool an, const QString& detail) {
                        if (!da) { return; }
                        wer->sendQueue.push(TciSendQueue::Priority::Control,
                            QStringLiteral("spot_quelle:%1,%2,%3;").arg(QLatin1String(id)).arg(an ? 1 : 0).arg(pk(detail)));
                    };
                    const auto sv = [&st](const char* k, const QVariant& v) { return st.value(QLatin1String(k), v).toString(); };
                    zeile("cluster", m && m->dxCluster(), m && m->dxCluster() && m->dxCluster()->isConnected(),
                          sv("DxClusterHost", QStringLiteral("dxc.nc7j.com")) + QLatin1Char(':') + sv("DxClusterPort", 7300));
                    zeile("rbn", m && m->rbn(), m && m->rbn() && m->rbn()->isConnected(),
                          sv("RbnHost", QStringLiteral("telnet.reversebeacon.net")) + QLatin1Char(':') + sv("RbnPort", 7000));
                    zeile("wsjtx", m && m->wsjtx(), m && m->wsjtx() && m->wsjtx()->isListening(),
                          sv("WsjtxAddress", QStringLiteral("224.0.0.1")) + QLatin1Char(':') + sv("WsjtxPort", 2237));
                    zeile("spotcollector", m && m->spotCollector(), m && m->spotCollector() && m->spotCollector()->isListening(),
                          QStringLiteral("UDP ") + sv("SpotCollectorPort", 9999));
                    zeile("pota", m && m->pota(), m && m->pota() && m->pota()->isPolling(),
                          QStringLiteral("every ") + sv("PotaPollInterval", 30) + QStringLiteral(" s"));
                    zeile("sota", m && m->sota(), m && m->sota() && m->sota()->isPolling(),
                          QStringLiteral("every ") + sv("SotaPollInterval", 60) + QStringLiteral(" s"));
                    zeile("freedv", m && m->freeDvReporter(), m && m->freeDvReporter() && m->freeDvReporter()->isConnected(),
                          QStringLiteral("qso.freedv.org"));
                    zeile("psk", m && m->pskReporter(), m && m->pskReporter() && m->pskReporter()->isListening(),
                          QStringLiteral("pskreporter.info"));
                    wer->sendQueue.push(TciSendQueue::Priority::Control, QStringLiteral("spot_quellen_ok:;"));
                };
                if (schalten) { QTimer::singleShot(1500, this, melden); } else { melden(); }
                return;
            }
        }

        // ── Mitschreiben aus der App (2026-12-14) ────────────────────────────
        //
        //     asr:1; / asr:0;  -> drueckt den Mitschreiben-Knopf des
        //                         Transcript-Panels; die Antwort ist
        //                         asr_ist:<0|1>; an die Dekoder-Abonnenten.
        //
        // Nur Empfang (Spracherkennung auf dem Hoerton), nie Senden.
        {
            const QString t = trimmed;
            if (t.startsWith(QStringLiteral("asr:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                emit asrSchaltenGewuenscht(t.mid(4).trimmed() == QStringLiteral("1"));
                return;
            }
        }

        // ── Der Geraetekasten der Fussleiste fuer die App (2026-12-14) ──────
        //
        //     station:;  -> station_ist:<name>,<zustand>;
        //
        // Wie StationBlock in der Fussleiste: der Name des zuletzt
        // gewaehlten Geraets (RadioModel::lastRadioName, vor der ersten
        // Verbindung der gespeicherte aus AppSettings::lastConnected) und
        // an | verbindet | aus. Bis heute zeigte die App dort den
        // TCI-Tarnnamen „SunSDR2PRO" -- das `device:` des Init-Bursts ist
        // nicht das Funkgeraet. Nur lesen.
        {
            const QString t = trimmed;
            if (t.compare(QStringLiteral("station"), Qt::CaseInsensitive) == 0
                || t.startsWith(QStringLiteral("station:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                QString name;
                QString zustand = QStringLiteral("aus");
                if (m_model) {
                    name = m_model->lastRadioName();
                    const auto cs = m_model->connectionState();
                    if (cs == Longpath::ConnectionState::Connected) {
                        zustand = QStringLiteral("an");
                    } else if (cs == Longpath::ConnectionState::Probing
                               || cs == Longpath::ConnectionState::Connecting) {
                        zustand = QStringLiteral("verbindet");
                    }
                }
                if (name.isEmpty()) {
                    AppSettings& st = AppSettings::instance();
                    if (const auto saved = st.savedRadio(st.lastConnected())) {
                        name = saved->info.name.isEmpty() ? saved->info.displayName()
                                                          : saved->info.name;
                    }
                }
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("station_ist:%1,%2;")
                        .arg(TciFeld::sicher(name), zustand));
                return;
            }
        }

        // ── Die Fusszeile des TX-Reiters fuer die App (2026-12-08) ──────────
        //
        //     tx_fuss:;  -> tx_fuss_ist:<mikrofon>,<profil>,<bandbreite>,
        //                    <vox>,<mon>,<lev>,<eq>,<cfc>,<2tone>,<apd>,<mic dB>,<swr prot>,<ps>,
        //                    <proc>,<proc dB>,<dexp>;
        //
        // Dieselben drei Angaben, die TxApplet unten zeigt: die
        // Mikrofonquelle (wie TxApplet: "PC mic" / "Radio mic" / "VAX"),
        // der Name des aktiven Profils und TransmitModel::filterDisplayText
        // fuer die Betriebsart der aktiven Scheibe ("100-2900 Hz · 2.8k BW").
        // Nur lesen -- an der Sendekette aendert die Abfrage nichts.
        //
        // TX-Schalter aus der App (2026-12-14), derselbe Befehl, den die
        // Flex-Bruecke fuer MON/APD kennt:
        //     tx_schalter:;                 -> tx_schalter_kann:VOX|MON|LEV|EQ|CFC|PROC|PROCDB|DEXP[|APD];
        //     tx_schalter:PROCDB,<0..20>;   Pegel des Sprachprozessors (PhoneCwApplet)
        //     tx_schalter:<Name>,<0|1>;     wie ein Klick auf den Knopf im
        //                                   TxApplet (TxApplet::schalteVonAussen),
        //                                   danach tx_fuss_ist wie unten.
        // 2-Tone bewusst nicht: es tastet den Sender.
        {
            const QString t = trimmed;
            const bool istSchalter = t.startsWith(QStringLiteral("tx_schalter"), Qt::CaseInsensitive)
                && !t.startsWith(QStringLiteral("tx_schalter_"), Qt::CaseInsensitive);
            if (istSchalter) {
                if (!session->authenticated) { return; }
                const int dp = t.indexOf(QLatin1Char(':'));
                QString rest = dp < 0 ? QString() : t.mid(dp + 1);
                if (rest.endsWith(QLatin1Char(';'))) { rest.chop(1); }
                const QStringList f = rest.split(QLatin1Char(','), Qt::SkipEmptyParts);
                if (f.size() < 2) {
                    QStringList kann{QStringLiteral("VOX"), QStringLiteral("MON"), QStringLiteral("LEV"),
                                     QStringLiteral("EQ"), QStringLiteral("CFC"), QStringLiteral("PROC"),
                                     QStringLiteral("PROCDB"), QStringLiteral("DEXP")};
                    if (m_model && m_model->istFlexVerbunden()) { kann << QStringLiteral("APD"); }
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("tx_schalter_kann:%1;").arg(kann.join(QLatin1Char('|'))));
                    return;
                }
                const QString name = f.at(0).trimmed().toUpper();
                const QString wert = f.at(1).trimmed();
                static const QStringList erlaubt{QStringLiteral("VOX"), QStringLiteral("MON"),
                    QStringLiteral("LEV"), QStringLiteral("EQ"), QStringLiteral("CFC"), QStringLiteral("APD"),
                    QStringLiteral("PROC"), QStringLiteral("DEXP")};
                // PROCDB: Pegel des Sprachprozessors 0..20 dB wie m_procSlider.
                if (name == QStringLiteral("PROCDB")) {
                    bool okDb = false;
                    const int db = wert.toInt(&okDb);
                    if (okDb && m_model) {
                        m_model->transmitModel().setCpdrLevelDb(std::clamp(db, 0, 20));
                    }
                } else if (!erlaubt.contains(name) || (wert != QStringLiteral("0") && wert != QStringLiteral("1"))) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("tx_schalter_err:%1;").arg(TciFeld::sicher(name)));
                    return;
                }
                if (name == QStringLiteral("PROCDB")) {
                    // oben schon gesetzt
                } else if (name == QStringLiteral("PROC") || name == QStringLiteral("DEXP")) {
                    // Phone-Seite (PhoneCwApplet): PROC = TransmitModel::cpdrOn,
                    // DEXP = dexpEnabled. Die Knoepfe dort folgen dem Modell
                    // (Model -> UI, echo-geschuetzt), also derselbe Stand wie
                    // nach einem Klick.
                    if (m_model) {
                        TransmitModel& txm = m_model->transmitModel();
                        if (name == QStringLiteral("PROC")) { txm.setCpdrOn(wert == QStringLiteral("1")); }
                        else { txm.setDexpEnabled(wert == QStringLiteral("1")); }
                    }
                } else {
                    emit txSchalterGewuenscht(name, wert == QStringLiteral("1"));
                }
                // weiter: tx_fuss_ist mit dem neuen Stand
            }
            if (istSchalter
                || t.compare(QStringLiteral("tx_fuss"), Qt::CaseInsensitive) == 0
                || t.startsWith(QStringLiteral("tx_fuss:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                QString mikro = QStringLiteral("PC mic");
                QString profil;
                QString breite;
                QString schalter;
                if (m_model) {
                    const TransmitModel& tx = m_model->transmitModel();
                    switch (tx.micSource()) {
                    case MicSource::Radio: mikro = QStringLiteral("Radio mic"); break;
                    case MicSource::Vax:   mikro = QStringLiteral("VAX");       break;
                    default:               mikro = QStringLiteral("PC mic");    break;
                    }
                    if (MicProfileManager* mp = m_model->micProfileManager()) {
                        profil = mp->activeProfileName();
                    }
                    SliceModel* slice = m_model->activeSlice();
                    breite = tx.filterDisplayText(slice ? slice->dspMode() : DSPMode::USB);
                    // Felder 4-11 (angehaengt): die Schalter, wie TxApplet
                    // sie setzt -- VOX, MON, LEV, EQ, CFC, 2-Tone, APD
                    // (leer, solange die Maschine APD nicht kennt) und der
                    // Mic-Regler der Flex in dB (leer ohne Flex).
                    const bool flex = m_model->istFlexVerbunden();
                    const auto b = [](bool an) { return an ? QStringLiteral("1") : QStringLiteral("0"); };
                    const FlexApdState& apd = m_model->flexApd();
                    schalter = QStringList{
                        b(tx.voxEnabled()), b(tx.monEnabled()), b(tx.txLevelerOn()),
                        b(tx.txEqEnabled()), b(tx.cfcEnabled()),
                        b(flex ? m_model->flexZweitonKnopfAn() : tx.isTwoToneActive()),
                        apd.bekannt() ? b(apd.eingeschaltet()) : QString(),
                        flex ? QString::number(m_model->flexMikGainDb()) : QString(),
                        // Feld 12: SWR Prot leuchtet (highSwrChanged, wie TxApplet).
                        b(m_model->swrProt().highSwr()),
                        // Feld 13: PS in der Fussleiste (TxSwitch Kind::Ps).
                        b(m_model->pureSignal() && m_model->pureSignal()->isEnabled()),
                        // Felder 14-16 (2026-12-14): Phone-Seite PROC an,
                        // PROC-Pegel in dB, DEXP an.
                        b(tx.cpdrOn()), QString::number(tx.cpdrLevelDb()), b(tx.dexpEnabled())
                    }.join(QLatin1Char(','));
                }
                if (schalter.isEmpty()) { schalter = QStringLiteral("0,0,0,0,0,0,,,0,0,0,0,0"); }
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("tx_fuss_ist:%1,%2,%3,%4;")
                        .arg(TciFeld::sicher(mikro), TciFeld::sicher(profil),
                             TciFeld::sicher(breite), schalter));
                return;
            }
        }

        // ── WSPR-Schalter DEEP und REPORT aus der App (2026-12-14) ─────────
        //
        //     wspr_schalter:;               -> wspr_schalter_ist:<deep 0|1>,<report 0|1>;
        //     wspr_schalter:<deep|report>,<0|1>;  wie die Knoepfe im
        //                                   WsprDecoderApplet, danach _ist
        //
        // REPORT meldet die Funde oeffentlich an wsprnet.org; ab Werk aus.
        // Der Zustand steht in AppSettings (Wspr/Deep, Wspr/ReportToWsprnet),
        // das Applet schreibt ihn beim Umschalten selbst dorthin.
        {
            const QString t = trimmed;
            if (t.startsWith(QStringLiteral("wspr_schalter"), Qt::CaseInsensitive)
                && !t.startsWith(QStringLiteral("wspr_schalter_ist"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                const int doppel = t.indexOf(QLatin1Char(':'));
                const QStringList f = doppel < 0 ? QStringList()
                    : t.mid(doppel + 1).split(QLatin1Char(','), Qt::SkipEmptyParts);
                if (f.size() == 2) {
                    const QString name = f.at(0).trimmed().toLower();
                    const QString wert = f.at(1).trimmed();
                    if ((name == QStringLiteral("deep") || name == QStringLiteral("report"))
                        && (wert == QStringLiteral("0") || wert == QStringLiteral("1"))) {
                        emit wsprSchalterGewuenscht(name, wert == QStringLiteral("1"));
                    }
                }
                const auto an = [](const char* key) {
                    return AppSettings::instance().value(QString::fromLatin1(key), QStringLiteral("False"))
                        .toString() == QStringLiteral("True") ? QStringLiteral("1") : QStringLiteral("0");
                };
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("wspr_schalter_ist:%1,%2;")
                        .arg(an("Wspr/Deep"), an("Wspr/ReportToWsprnet")));
                return;
            }
        }

        // ── Settings Backups aus der App (2026-12-14) ─────────────────────
        //
        //     einst_sicherungen;          -> einst_sicherungen_ist:<anzahl>,<liste>;
        //                                    liste: <epoch>:<auto 0|1>:<bytes>:<text>
        //                                    mit „|" getrennt, neueste zuerst,
        //                                    hoechstens 40
        //     einst_sichern:<text>;       „Take Backup Now" (vorher gespeichert,
        //                                    wie der Dialog), danach die Liste;
        //                                    misslingt es: einst_sicherung_err:<text>;
        //
        // Texte prozentkodiert. Das Zurueckspielen gibt es hier bewusst nicht:
        // es beendet Longpath, und das soll am Mac geschehen, nicht vom Telefon.
        {
            const QString t = trimmed;
            const auto pk = [](const QString& x) { return QString::fromLatin1(QUrl::toPercentEncoding(x)); };
            const auto liste = [&]() {
                SettingsBackup b(AppSettings::instance().filePath());
                const QList<SettingsBackupInfo> alle = b.orderedBackups();
                QStringList z;
                for (const SettingsBackupInfo& i : alle) {
                    if (z.size() >= 40) { break; }
                    z << QStringLiteral("%1:%2:%3:%4").arg(i.secondsSinceEpoch)
                             .arg(i.automatic ? 1 : 0).arg(i.sizeBytes).arg(pk(i.description));
                }
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("einst_sicherungen_ist:%1,%2;").arg(alle.size()).arg(z.join(QLatin1Char('|'))));
            };
            if (t.compare(QStringLiteral("einst_sicherungen"), Qt::CaseInsensitive) == 0
                || t.compare(QStringLiteral("einst_sicherungen:"), Qt::CaseInsensitive) == 0) {
                if (!session->authenticated) { return; }
                liste();
                return;
            }
            if (t.startsWith(QStringLiteral("einst_sichern:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                const QString text = QUrl::fromPercentEncoding(t.mid(14).toLatin1()).trimmed();
                if (text.isEmpty()) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("einst_sicherung_err:%1;").arg(pk(QStringLiteral("description missing"))));
                    return;
                }
                SettingsBackup b(AppSettings::instance().filePath());
                b.setFlushHook([]() { AppSettings::instance().save(); });
                // Wie der Dialog (SettingsBackupDialog.cpp, kKeyPrune): danach
                // ausduennen nur, wenn der Betreiber es dort eingeschaltet hat.
                b.setPruneEnabled(AppSettings::instance().value(QStringLiteral("PruneBackups"),
                                                                QStringLiteral("False")).toString()
                                  == QStringLiteral("True"));
                QString err;
                if (b.takeBackup(text, false, &err).isEmpty()) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("einst_sicherung_err:%1;").arg(pk(err.isEmpty() ? QStringLiteral("backup failed") : err)));
                }
                liste();
                return;
            }
        }

        // ── Kanalzug-Profil und TX-Bandbreite aus der App (2026-12-14) ──────
        //
        //     strip_profil:;               -> strip_profil_ist:<an 0|1>,<aktiv>,
        //                                     <eigene a|b|c>,<mitgelieferte, noch
        //                                     nicht angelegt a|b>;
        //     strip_profil_waehle:<name>;  wie das Profilmenue im TxApplet
        //                                  (Sicherung „Zuletzt bearbeitet"
        //                                  vorher), danach strip_profil_ist
        //     tx_bw:<low>,<high>;          Sendebandbreite wie die Knoepfe im
        //                                  TxApplet (BEIDE Grenzen)
        //     strip_an:<0|1>;              der Schalter „Strip" im TX-Feld
        //                                  (ueber das Kanalzug-Fenster),
        //                                  danach strip_profil_ist
        //
        // Namen prozentkodiert: ein Profilname darf Komma und Semikolon
        // enthalten. Betreiber 2026-12-14: Profile und Bandbreite „unter TX
        // zum Auswaehlen" -- die App bekommt dieselben Knoepfe.
        {
            const QString t = trimmed;
            const auto pk = [](const QString& x) { return QString::fromLatin1(QUrl::toPercentEncoding(x)); };
            const auto stripStand = [&]() {
                StripChain* c = m_model ? m_model->stripChain() : nullptr;
                const QStringList eigene = StripSettings::userPresetNames();
                QStringList e, m;
                for (const QString& n : eigene) { e << pk(n); }
                for (const QString& n : StripSettings::shippedProfileNames()) {
                    if (!eigene.contains(n)) { m << pk(n); }
                }
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("strip_profil_ist:%1,%2,%3,%4;")
                        .arg(c && c->isEnabled() ? QStringLiteral("1") : QStringLiteral("0"),
                             pk(StripSettings::activePresetName()),
                             e.join(QLatin1Char('|')), m.join(QLatin1Char('|'))));
            };
            if (t.compare(QStringLiteral("strip_profil"), Qt::CaseInsensitive) == 0
                || t.compare(QStringLiteral("strip_profil:"), Qt::CaseInsensitive) == 0) {
                if (!session->authenticated) { return; }
                stripStand();
                return;
            }
            if (t.startsWith(QStringLiteral("strip_profil_waehle:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                const QString name = QUrl::fromPercentEncoding(t.mid(20).toLatin1());
                if (!name.isEmpty()) { emit stripProfilGewuenscht(name); }
                stripStand();
                return;
            }
            if (t.startsWith(QStringLiteral("strip_an:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                const QString w = t.mid(9).trimmed();
                if (w == QLatin1String("0") || w == QLatin1String("1")) {
                    emit stripSchaltenGewuenscht(w == QLatin1String("1"));
                }
                stripStand();
                return;
            }
            // Die Stufen des Kanalzugs, nur lesen (2026-12-15) -- fuer die
            // Uebersicht in der App, wie die Kartenreihe oben im Fenster:
            //     strip_stufen:; -> strip_stufen_ist:<an 0|1>,<ein dB>,<aus dB>,
            //                       <je Stufe 0|1, | getrennt>,<Einschuebe
            //                       name:0|1, | getrennt, leer = frei>;
            // Reihenfolge der Stufen wie StripChain::Stage. Pegel -120 heisst
            // „noch nichts gehoert". Geschaltet wird hier nichts.
            if (t.compare(QStringLiteral("strip_stufen"), Qt::CaseInsensitive) == 0
                || t.compare(QStringLiteral("strip_stufen:"), Qt::CaseInsensitive) == 0) {
                if (!session->authenticated) { return; }
                StripChain* c = m_model ? m_model->stripChain() : nullptr;
                QStringList stufen;
                for (int i = 0; i < StripChain::kStageCount; ++i) {
                    stufen << ((c && c->stageEnabled(static_cast<StripChain::Stage>(i)))
                                   ? QStringLiteral("1") : QStringLiteral("0"));
                }
                QStringList einschuebe;
                for (int i = 0; i < StripChain::kInsertCount; ++i) {
                    AudioPlugin* p = c ? c->insertPlugin(i) : nullptr;
                    // Dritter Teil (2026-12-15): die Stelle in der Kette wie
                    // im Fenster -- 0 vor der ersten Stufe der Reihenfolge,
                    // kStageCount hinter der letzten.
                    einschuebe << (p ? pk(p->descriptor().name) + QLatin1Char(':')
                                           + (c->insertEnabled(i) ? QLatin1Char('1') : QLatin1Char('0'))
                                           + QLatin1Char(':') + QString::number(c->insertPosition(i))
                                     : QString());
                }
                // Sechstes Feld (2026-12-15): die Reihenfolge der Stufen, wie
                // die Kartenreihe im Kanalzug-Fenster sie zeigt (einstellbar,
                // StripChain::stageOrder) -- Stufennummern nach StripChain::Stage.
                QStringList reihe;
                if (c) {
                    for (StripChain::Stage st : c->stageOrder()) { reihe << QString::number(static_cast<int>(st)); }
                }
                const auto db = [](float v) { return QString::number(std::isfinite(v) ? v : -120.0f, 'f', 1); };
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("strip_stufen_ist:%1,%2,%3,%4,%5,%6;")
                        .arg(c && c->isEnabled() ? QStringLiteral("1") : QStringLiteral("0"),
                             db(c ? c->inputPeakDb() : -120.0f), db(c ? c->outputPeakDb() : -120.0f),
                             stufen.join(QLatin1Char('|')), einschuebe.join(QLatin1Char('|')),
                             reihe.join(QLatin1Char('|'))));
                return;
            }
            if (t.startsWith(QStringLiteral("tx_bw:"), Qt::CaseInsensitive)) {
                if (!session->authenticated || !m_model) { return; }
                const QStringList f = t.mid(6).split(QLatin1Char(','));
                bool ok1 = false, ok2 = false;
                const int lo = f.value(0).toInt(&ok1), hi = f.value(1).toInt(&ok2);
                if (ok1 && ok2 && lo >= 0 && hi > lo && hi <= 10000) {
                    TransmitModel& tx = m_model->transmitModel();
                    tx.setFilterLow(lo);
                    tx.setFilterHigh(hi);
                }
                return;
            }
        }

        // ── Notch-Filter aus der App (2026-12-12, Longpath-eigen) ───────────
        //
        //     notch_list:;                     -> notch_ist:...
        //     notch_add:<hz>[,narrow];         wie „Add notch here" (Breite
        //                                      200 Hz, narrow 100 Hz)
        //     notch_move:<id>,<hz>;            Mitte ziehen
        //     notch_width:<id>,<hz>;           Breite
        //     notch_active:<id>,<0|1>;         einzelne Kerbe ein/aus
        //     notch_remove:<id>;  notch_remove_all:;
        //     notch_tnf:<0|1>;                 alle gemeinsam (DSP -> TNF)
        //
        // Dieselben Wege wie MainWindow::onNotch*Requested: addNotchForSlice
        // der aktiven Scheibe, sonst NotchModel direkt. Die Rueckfrage vor
        // „alle entfernen" stellt die App. Jede Aenderung meldet notch_ist
        // an alle (siehe oben), notch_list fragt sie einzeln ab;
        // Abgelehntes -> notch_err:<grund>;
        {
            const QString t = trimmed;
            const QString kopf = t.section(QLatin1Char(':'), 0, 0).trimmed().toLower();
            if (kopf.startsWith(QStringLiteral("notch_"))) {
                if (!session->authenticated) { return; }
                NotchModel* nm = m_model ? m_model->notchModel() : nullptr;
                const auto antwort = [&](const QString& z) {
                    session->sendQueue.push(TciSendQueue::Priority::Control, z);
                };
                if (!nm) { antwort(QStringLiteral("notch_err:kein notch;")); return; }
                const QStringList a = t.section(QLatin1Char(':'), 1).split(QLatin1Char(','));
                bool ok1 = false, ok2 = false;
                const double z1 = a.value(0).trimmed().toDouble(&ok1);
                const double z2 = a.value(1).trimmed().toDouble(&ok2);
                bool getan = true;
                if (kopf == QStringLiteral("notch_list")) {
                    antwort(notchIstZeile());
                    return;
                } else if (kopf == QStringLiteral("notch_add") && ok1) {
                    const bool schmal = a.value(1).trimmed().compare(QStringLiteral("narrow"), Qt::CaseInsensitive) == 0;
                    const int id = m_model->addNotchForSlice(m_model->activeSlice(), z1,
                        schmal ? NotchModel::kNarrowNotchWidthHz : NotchModel::kDefaultNotchWidthHz);
                    getan = id >= 0;
                } else if (kopf == QStringLiteral("notch_move") && ok1 && ok2) {
                    getan = nm->setCenter(static_cast<int>(z1), z2);
                } else if (kopf == QStringLiteral("notch_width") && ok1 && ok2) {
                    getan = nm->setWidth(static_cast<int>(z1), z2);
                } else if (kopf == QStringLiteral("notch_active") && ok1 && ok2) {
                    getan = nm->setActive(static_cast<int>(z1), z2 != 0.0);
                } else if (kopf == QStringLiteral("notch_remove") && ok1) {
                    getan = nm->removeNotch(static_cast<int>(z1));
                } else if (kopf == QStringLiteral("notch_remove_all")) {
                    nm->clear();
                } else if (kopf == QStringLiteral("notch_tnf") && ok1) {
                    // DSP -> TNF der App (2026-12-13): alle Kerben gemeinsam
                    // ein oder umgangen, wie m_tnfAction (NotchModel::
                    // setGlobalEnabled). Das erste Feld von notch_ist meldet es.
                    nm->setGlobalEnabled(z1 != 0.0);
                } else {
                    antwort(QStringLiteral("notch_err:unbekannt %1;").arg(TciFeld::sicher(kopf)));
                    return;
                }
                if (!getan) { antwort(QStringLiteral("notch_err:abgelehnt;")); }
                antwort(notchIstZeile());
                return;
            }
        }

        // ── Bakenmonitor aus der App (2026-12-12, Longpath-eigen) ───────────
        //
        //     baken:;            -> baken_plan:... und baken_ist:...
        //     baken_start:;  baken_stop:;  baken_band:<0..4|-1>;
        //
        // MainWindow fuehrt aus (Fenster bleibt verborgen); der Stand kommt
        // ueber meldeBaken() an alle. Nur Empfang, wie am Mac.
        {
            const QString t = trimmed;
            const QString kopf = t.section(QLatin1Char(':'), 0, 0).trimmed().toLower();
            if (kopf == QStringLiteral("baken") || kopf == QStringLiteral("baken_start")
                || kopf == QStringLiteral("baken_stop") || kopf == QStringLiteral("baken_band")) {
                if (!session->authenticated) { return; }
                if (kopf == QStringLiteral("baken")) {
                    session->sendQueue.push(TciSendQueue::Priority::Control, bakenPlanZeile());
                } else if (m_bakenBefehl) {
                    bool ok = false;
                    const int band = t.section(QLatin1Char(':'), 1).trimmed().toInt(&ok);
                    m_bakenBefehl(kopf.mid(6), ok ? band : -1);
                }
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    m_bakenStand.isEmpty() ? QStringLiteral("baken_ist:0,-1,-1,-1,,,;") : m_bakenStand);
                return;
            }
        }

        // ── RX-Equalizer aus der App (2026-12-12, Longpath-eigen) ───────────
        //
        //     rx_eq:;                          -> rx_eq_ist:...
        //     rx_eq_set:on,<0|1>;  rx_eq_set:band,<0..9>,<dB>;
        //     rx_eq_set:preamp,<dB>;  rx_eq_set:preset,<flat|speech>;
        //
        // Wie EqApplet, Seite RX: SliceModel::setRxEq* der aktiven Scheibe;
        // die Modelle klammern selbst (-12..+15).
        {
            const QString t = trimmed;
            const QString kopf = t.section(QLatin1Char(':'), 0, 0).trimmed().toLower();
            if (kopf == QStringLiteral("rx_eq") || kopf == QStringLiteral("rx_eq_set")) {
                if (!session->authenticated) { return; }
                SliceModel* sl = m_model ? m_model->activeSlice() : nullptr;
                if (kopf == QStringLiteral("rx_eq_set") && sl) {
                    const QStringList a = t.section(QLatin1Char(':'), 1).split(QLatin1Char(','));
                    const QString feld = a.value(0).trimmed().toLower();
                    bool ok1 = false, ok2 = false;
                    const int w1 = a.value(1).trimmed().toInt(&ok1);
                    const int w2 = a.value(2).trimmed().toInt(&ok2);
                    if (feld == QStringLiteral("on") && ok1) {
                        sl->setRxEqEnabled(w1 != 0);
                    } else if (feld == QStringLiteral("band") && ok1 && ok2
                               && w1 >= 0 && w1 < SliceModel::kRxEqNumBands) {
                        sl->setRxEqBandDb(w1, w2);
                    } else if (feld == QStringLiteral("preamp") && ok1) {
                        sl->setRxEqPreampDb(w1);
                    } else if (feld == QStringLiteral("preset")) {
                        // Dieselben Kurven wie EqApplet.cpp kKurveFlach /
                        // kKurveSprache ([0] = Vorverstaerkung).
                        static constexpr std::array<int, 11> kFlach{{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
                        static constexpr std::array<int, 11> kSprache{{0, -12, -12, -12, -1, 1, 4, 9, 12, -10, -10}};
                        const std::array<int, 11>& k =
                            a.value(1).trimmed() == QStringLiteral("speech") ? kSprache : kFlach;
                        sl->setRxEqPreampDb(k[0]);
                        for (int i = 0; i < SliceModel::kRxEqNumBands; ++i) {
                            sl->setRxEqBandDb(i, k[static_cast<std::size_t>(i) + 1]);
                        }
                    }
                }
                session->sendQueue.push(TciSendQueue::Priority::Control, rxEqIstZeile());
                return;
            }
            // TX-Seite (2026-12-12) wie EqApplet, Seite TX: TransmitModel.
            //     tx_eq:;  tx_eq_set:on|band|preamp|preset,... wie oben.
            // Formt nur den Klang; senden kann damit nichts.
            if (kopf == QStringLiteral("tx_eq") || kopf == QStringLiteral("tx_eq_set")) {
                if (!session->authenticated) { return; }
                if (!m_model) { return; }
                TransmitModel& tm = m_model->transmitModel();
                if (kopf == QStringLiteral("tx_eq_set")) {
                    const QStringList a = t.section(QLatin1Char(':'), 1).split(QLatin1Char(','));
                    const QString feld = a.value(0).trimmed().toLower();
                    bool ok1 = false, ok2 = false;
                    const int w1 = a.value(1).trimmed().toInt(&ok1);
                    const int w2 = a.value(2).trimmed().toInt(&ok2);
                    if (feld == QStringLiteral("on") && ok1) {
                        tm.setTxEqEnabled(w1 != 0);
                    } else if (feld == QStringLiteral("band") && ok1 && ok2
                               && w1 >= 0 && w1 < tm.txEqNumBands()) {
                        tm.setTxEqBand(w1, w2);
                    } else if (feld == QStringLiteral("preamp") && ok1) {
                        tm.setTxEqPreamp(w1);
                    } else if (feld == QStringLiteral("preset")) {
                        // Dieselben Kurven wie EqApplet.cpp kKurveFlach /
                        // kKurveSprache ([0] = Vorverstaerkung).
                        static constexpr std::array<int, 11> kFlach{{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
                        static constexpr std::array<int, 11> kSprache{{0, -12, -12, -12, -1, 1, 4, 9, 12, -10, -10}};
                        const std::array<int, 11>& k =
                            a.value(1).trimmed() == QStringLiteral("speech") ? kSprache : kFlach;
                        tm.setTxEqPreamp(k[0]);
                        for (int i = 0; i < tm.txEqNumBands(); ++i) {
                            tm.setTxEqBand(i, k[static_cast<std::size_t>(i) + 1]);
                        }
                    }
                }
                session->sendQueue.push(TciSendQueue::Priority::Control, txEqIstZeile());
                return;
            }
        }

        // ── Band Stack aus der App (2026-12-12, Longpath-eigen) ─────────────
        //
        //     bs_list:;                        -> bs_ist:...
        //     bs_go:<id>;  bs_add:;  bs_save:<id>;  bs_delete:<id>;
        //     bs_rename:<id>,<name prozentkodiert>;
        //     bs_lock:<id>,<0|1>;  bs_always:<id>,<0|1>;
        //
        // Dieselben Aufrufe wie BandStackApplet (goTo/add/saveHere/edit/
        // setReturn/remove), immer fuer die aktive Scheibe. Abgelehntes ->
        // bs_err:<grund prozentkodiert>; danach immer bs_ist.
        {
            const QString t = trimmed;
            const QString kopf = t.section(QLatin1Char(':'), 0, 0).trimmed().toLower();
            if (kopf.startsWith(QStringLiteral("bs_"))) {
                if (!session->authenticated) { return; }
                const auto antwort = [&](const QString& z) {
                    session->sendQueue.push(TciSendQueue::Priority::Control, z);
                };
                BandStackController* stapel = m_model ? m_model->bandStack() : nullptr;
                SliceModel* aktiv = m_model ? m_model->activeSlice() : nullptr;
                if (!stapel || !stapel->isReady() || !aktiv) {
                    antwort(QStringLiteral("bs_err:%1;").arg(QString::fromLatin1(QUrl::toPercentEncoding(
                        stapel ? stapel->unavailableReason() : QStringLiteral("no band stack")))));
                    antwort(bandstapelIstZeile());
                    return;
                }
                const int sid = aktiv->sliceIndex();
                const QStringList a = t.section(QLatin1Char(':'), 1).split(QLatin1Char(','));
                const QString id = QUrl::fromPercentEncoding(a.value(0).trimmed().toUtf8());
                const bool an = a.value(1).trimmed() == QStringLiteral("1");
                QString grund;
                bool ok = true;
                if (kopf == QStringLiteral("bs_list")) {
                    antwort(bandstapelIstZeile());
                    return;
                } else if (kopf == QStringLiteral("bs_go")) {
                    ok = stapel->goTo(sid, id, {}, &grund);
                } else if (kopf == QStringLiteral("bs_add")) {
                    ok = stapel->add(sid, {}, &grund);
                } else if (kopf == QStringLiteral("bs_save")) {
                    ok = stapel->saveHere(sid, id, {}, &grund);
                } else if (kopf == QStringLiteral("bs_delete")) {
                    ok = stapel->remove(id, &grund);
                } else if (kopf == QStringLiteral("bs_rename")) {
                    const QString name = QUrl::fromPercentEncoding(a.value(1).toUtf8()).trimmed();
                    ok = stapel->edit(id, name, std::nullopt, &grund);
                } else if (kopf == QStringLiteral("bs_lock")) {
                    ok = stapel->edit(id, std::nullopt, an, &grund);
                } else if (kopf == QStringLiteral("bs_always")) {
                    const BandStackEntry* e = stapel->store().entry(id);
                    if (!e) {
                        ok = false; grund = QStringLiteral("This entry no longer exists");
                    } else {
                        ok = stapel->setReturn(e->band,
                            an ? BandStackReturnMode::Specific : BandStackReturnMode::Current,
                            an ? id : QString(), &grund);
                    }
                } else {
                    antwort(QStringLiteral("bs_err:unbekannt;"));
                    return;
                }
                if (!ok) {
                    antwort(QStringLiteral("bs_err:%1;").arg(QString::fromLatin1(QUrl::toPercentEncoding(
                        grund.isEmpty() ? QStringLiteral("refused") : grund))));
                }
                antwort(bandstapelIstZeile());
                return;
            }
        }

        // ── Was der RX-Reiter zeigt und TCI nicht kennt (2026-12-08) ────────
        //
        //     rx_fuss:;  -> rx_fuss_ist:<snb>,<rxl>,<apf hz>,<att name>,<att wert>,<agc auto>,<agc-t>,<tnf>,<kerben>,<rxl dB>,<ant sichtbar>;
        //     agc_t:<schwelle>;  -> setzt AGC-T (-160..0), Antwort rx_fuss_ist
        //     rx_fuss_set:<rx>,<feld>,<wert>;  -> setzt SNB/RXL/APF/AUTO/ATT (2026-12-12)
        //     (seit 2026-12-12 zusaetzlich ,<att liste a|b|c>,<att min>,<att max>)
        //
        // Fuer die aktive Scheibe, wie RxApplet sie setzt: SNB und RXL als
        // 0/1, der APF-Versatz in Hz, die ATT-Zeile als Name (ATT / S-ATT /
        // A-ATT) und Wert (Vorverstaerker-Eintrag wie "0dB" oder "12 dB"),
        // AUTO der AGC-T als 0/1. Nur lesen.
        {
            const QString t = trimmed;
            const bool setzeAgcT = t.startsWith(QStringLiteral("agc_t:"), Qt::CaseInsensitive);
            // rx_fuss_set:<rx>,<feld>,<wert>; (2026-12-12, App: „ATT, AGC
            // AUTO, SNB, APF, RXL bedienbar"). Dieselben Setzer wie die
            // Knoepfe im RxApplet; nichts davon sendet. Felder:
            //   snb 0|1      -> SliceModel::setSnbEnabled
            //   rxl 0|1      -> setRxLevelerMode(Auto | Off); am Mac nimmt
            //                   der Knopf die zuletzt gewaehlte Art, die
            //                   kennt nur das Applet -- hier immer Auto
            //   apf <hz>     -> setApfTuneHz, -500..500 wie m_apfSlider
            //   auto 0|1     -> setAutoAgcEnabled (AUTO neben AGC-T)
            //   att <dB>     -> StepAttenuatorController::setAttenuation
            //                   (S-ATT, in den Grenzen des Geraets)
            //   preamp <text> -> setPreampMode mit dem Eintrag dieses Namens
            //                   (ATT-Klappliste, preampItemsForBoard)
            // Antwort: rx_fuss_ist wie unten; Unbekanntes -> rx_fuss_err.
            const bool setzeFeld = t.startsWith(QStringLiteral("rx_fuss_set:"), Qt::CaseInsensitive);
            if (setzeFeld) {
                if (!session->authenticated) { return; }
                QString rest = t.mid(12);
                if (rest.endsWith(QLatin1Char(';'))) { rest.chop(1); }
                const QStringList f = rest.split(QLatin1Char(','));
                const QString feld = f.value(1).trimmed().toLower();
                const QString wert = f.value(2).trimmed();
                SliceModel* sc = nullptr;
                if (m_model) {
                    bool okRx = false;
                    const int rx = f.value(0).trimmed().toInt(&okRx);
                    if (okRx) { sc = m_model->sliceById(rx); }
                    if (!sc) { sc = m_model->activeSlice(); }
                }
                bool okW = false;
                const int zahl = wert.toInt(&okW);
                StepAttenuatorController* att = m_model ? m_model->stepAttController() : nullptr;
                bool getan = false;
                if (sc && okW && feld == QStringLiteral("snb")) { sc->setSnbEnabled(zahl != 0); getan = true; }
                else if (sc && okW && feld == QStringLiteral("rxl")) {
                    sc->setRxLevelerMode(zahl != 0 ? RxLevelerMode::Auto : RxLevelerMode::Off); getan = true;
                }
                else if (sc && okW && feld == QStringLiteral("apf")) { sc->setApfTuneHz(std::clamp(zahl, -500, 500)); getan = true; }
                else if (sc && okW && feld == QStringLiteral("auto")) { sc->setAutoAgcEnabled(zahl != 0); getan = true; }
                else if (att && okW && feld == QStringLiteral("att")) {
                    att->setAttenuation(std::clamp(zahl, att->minAttenuation(), att->maxAttenuation()));
                    getan = true;
                }
                else if (att && feld == QStringLiteral("preamp") && m_model) {
                    const auto liste = BoardCapsTable::preampItemsForBoard(
                        m_model->hardwareProfile().effectiveBoard,
                        m_model->boardCapabilities().hasAlexFilters);
                    const QString name = TciFeld::sicher(wert);
                    for (const auto& e : liste) {
                        if (TciFeld::sicher(QString::fromLatin1(e.label)) == name) {
                            att->setPreampMode(static_cast<PreampMode>(e.modeInt));
                            getan = true;
                            break;
                        }
                    }
                }
                if (!getan) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                        QStringLiteral("rx_fuss_err:%1;").arg(TciFeld::sicher(feld)));
                    return;
                }
                // weiter unten antwortet rx_fuss_ist fuer diese Scheibe
            }
            if (setzeAgcT || setzeFeld
                || t.compare(QStringLiteral("rx_fuss"), Qt::CaseInsensitive) == 0
                || t.startsWith(QStringLiteral("rx_fuss:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                // agc_t:<schwelle>; setzt den AGC-T-Regler des RxApplet
                // (SliceModel::agcThreshold, -160..0) der aktiven Scheibe --
                // dieselbe Groesse, die am Flex als agc_threshold ankommt
                // (MainWindow_Flex, sendeFlexAgcSchwelle). TCI `agc_gain`
                // ist etwas anderes (WDSP-Top, rfGain) und wirkt am Flex
                // nicht. Geantwortet wird mit rx_fuss_ist.
                //
                // Mit Empfaengernummer wie die TCI-Befehle sonst:
                // rx_fuss:<rx>; und agc_t:<rx>,<schwelle>; -- ohne sie
                // (rx_fuss:; / agc_t:<schwelle>;) gilt die aktive Scheibe.
                const int dp = t.indexOf(QLatin1Char(':'));
                const QStringList teile = dp < 0 ? QStringList()
                    : t.mid(dp + 1).split(QLatin1Char(','), Qt::SkipEmptyParts);
                SliceModel* scheibe = nullptr;
                if (m_model) {
                    const bool mitRx = (setzeAgcT || setzeFeld) ? teile.size() >= 2 : teile.size() >= 1;
                    if (mitRx) {
                        bool okRx = false;
                        const int rx = teile.at(0).trimmed().toInt(&okRx);
                        if (okRx) { scheibe = m_model->sliceById(rx); }
                    }
                    if (!scheibe) { scheibe = m_model->activeSlice(); }
                }
                if (setzeAgcT && scheibe && !teile.isEmpty()) {
                    bool ok = false;
                    const int v = teile.last().trimmed().toInt(&ok);
                    if (ok) { scheibe->setAgcThreshold(std::clamp(v, -160, 0)); }
                }
                const auto b = [](bool an) { return an ? QStringLiteral("1") : QStringLiteral("0"); };
                QString snb = b(false), rxl = b(false), apf = QStringLiteral("0"), autoAgc = b(false);
                QString attName = QStringLiteral("ATT"), attWert, agcT;
                QString tnf = b(false), kerben = QStringLiteral("0");
                QString rxlDb;   // Feld 10: leer = „——“ wie refreshRxlReadout
                // Feld 11: Antennenknoepfe im Kopf sichtbar -- dieselbe Regel
                // wie RxApplet::setBoardCapabilities (Alex und >= 3 Eingaenge).
                QString antSicht = b(false);
                // Felder 12-14 (2026-12-12): die ATT-Klappliste (Eintraege mit
                // „|" getrennt) und die Grenzen der S-ATT in dB, damit die App
                // bedienen kann, was sie bisher nur zeigte.
                QString attListe, attMin, attMax;
                if (m_model) {
                    const BoardCapabilities& caps = m_model->boardCapabilities();
                    antSicht = b(caps.hasAlex && caps.antennaInputCount >= 3);
                }
                if (m_model) {
                    // Felder 8/9: TNF der Fussleiste (MainWindow::refreshTnfIndicator):
                    // Hauptschalter und Zahl der Kerben -- aus und Kerben da
                    // heisst am Mac bernsteinfarben durchgestrichen.
                    if (NotchModel* n = m_model->notchModel()) {
                        tnf = b(n->globalEnabled());
                        kerben = QString::number(n->notches().size());
                    }
                    if (SliceModel* s = scheibe) {
                        agcT = QString::number(s->agcThreshold());
                        snb = b(s->snbEnabled());
                        rxl = b(s->rxLevelerMode() != RxLevelerMode::Off);
                        if (s->rxLevelerMode() != RxLevelerMode::Off
                            && RxLeveler::modeAllows(s->dspMode())) {
                            const double dB = s->rxLevelerGainDb();
                            rxlDb = QString::number(std::isfinite(dB) ? std::lround(dB) : 0L);
                        }
                        apf = QString::number(s->apfTuneHz());
                        autoAgc = b(s->autoAgcEnabled());
                    }
                    if (StepAttenuatorController* att = m_model->stepAttController()) {
                        attMin = QString::number(att->minAttenuation());
                        attMax = QString::number(att->maxAttenuation());
                        {
                            QStringList n;
                            for (const auto& e : BoardCapsTable::preampItemsForBoard(
                                     m_model->hardwareProfile().effectiveBoard,
                                     m_model->boardCapabilities().hasAlexFilters)) {
                                n << TciFeld::sicher(QString::fromLatin1(e.label)).replace(QLatin1Char('|'), QLatin1Char('/'));
                            }
                            attListe = n.join(QLatin1Char('|'));
                        }
                        if (att->stepAttEnabled()) {
                            attName = att->autoAttEnabled() ? QStringLiteral("A-ATT") : QStringLiteral("S-ATT");
                            attWert = QStringLiteral("%1 dB").arg(att->attenuatorDb());
                        } else {
                            const int modus = static_cast<int>(att->preampMode());
                            const auto liste = BoardCapsTable::preampItemsForBoard(
                                m_model->hardwareProfile().effectiveBoard,
                                m_model->boardCapabilities().hasAlexFilters);
                            for (const auto& e : liste) {
                                if (e.modeInt == modus) { attWert = QString::fromLatin1(e.label); break; }
                            }
                        }
                    }
                }
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("rx_fuss_ist:%1,%2,%3,%4,%5,%6,%7,%8,%9,%10,%11,%12,%13,%14;")
                        .arg(snb, rxl, apf, attName, TciFeld::sicher(attWert), autoAgc, agcT, tnf, kerben)
                        .arg(rxlDb, antSicht, attListe, attMin, attMax));
                return;
            }
        }

        // ── Kiwi aus der App: Verzeichnis, dazu, weg, Lautstaerke, Ton ──
        //   kiwi_dir:;                 -> kiwi_dir:.. / kiwi_dirs:n;
        //   kiwi_add:<endpoint>,<name>; kiwi_close:<id>; kiwi_vol:<id>,<dB>;
        //   kiwi_ton:1|0;               -> RX-Audio Empfaenger 8 (siehe kiwiTon)
        // Nur Empfang; Freitext prozentkodiert.
        {
            const QString t = trimmed;
            const QString kopf = t.section(QLatin1Char(':'), 0, 0).trimmed().toLower();
            if (kopf == QStringLiteral("kiwi_dir") || kopf == QStringLiteral("kiwi_add")
                || kopf == QStringLiteral("kiwi_close") || kopf == QStringLiteral("kiwi_vol")
                || kopf == QStringLiteral("kiwi_ton")) {
                if (!session->authenticated) { return; }
                QStringList teile = t.section(QLatin1Char(':'), 1).split(QLatin1Char(','));
                for (QString& x : teile) {
                    x = QUrl::fromPercentEncoding(x.trimmed().toUtf8());
                }
                if (kopf == QStringLiteral("kiwi_ton")) {
                    session->kiwiTonAbo = teile.value(0) == QStringLiteral("1");
                    return;
                }
                const QString befehl = kopf.mid(5);
                const QString grund = m_kiwiZusatz ? m_kiwiZusatz(befehl, teile)
                                                   : QStringLiteral("keine Kiwis");
                const QString id = befehl == QStringLiteral("dir") || befehl == QStringLiteral("add")
                                       ? QString() : teile.value(0);
                session->sendQueue.push(TciSendQueue::Priority::Control, grund.isEmpty()
                    ? QStringLiteral("kiwi_ok:%1,%2;").arg(befehl, TciFeld::sicher(id))
                    : QStringLiteral("kiwi_err:%1,%2,%3;").arg(befehl, TciFeld::sicher(id),
                                                               TciFeld::sicher(grund)));
                if (grund.isEmpty() && befehl != QStringLiteral("dir")) { kiwiStreifenGeaendert(); }
                return;
            }
        }

        // ── Kiwi-Wasserfallstreifen (2026-12-12) ──────────────────────────
        //
        // Siehe TciServer::kiwiZeileRahmen. Abo/Liste nur lesen; die
        // Knoepfe tun, was die Knoepfe am Streifen tun -- nichts davon sendet.
        {
            const QString t = trimmed;
            const QString kopf = t.section(QLatin1Char(':'), 0, 0).trimmed().toLower();
            if (kopf == QStringLiteral("kiwi_wf") || kopf == QStringLiteral("kiwi_strips")
                || kopf == QStringLiteral("kiwi_sound") || kopf == QStringLiteral("kiwi_solo")
                || kopf == QStringLiteral("kiwi_power") || kopf == QStringLiteral("kiwi_zoom")) {
                if (!session->authenticated) { return; }
                const QStringList teile = t.section(QLatin1Char(':'), 1).split(QLatin1Char(','));
                const QString id = teile.value(0).trimmed();
                if (kopf == QStringLiteral("kiwi_wf")) {
                    session->kiwiWfAbo = id != QStringLiteral("0");
                    if (session->kiwiWfAbo) { kiwiListeSenden(session.get()); }
                    return;
                }
                if (kopf == QStringLiteral("kiwi_strips")) {
                    kiwiListeSenden(session.get());
                    return;
                }
                const QString befehl = kopf.mid(5);
                const QString w = teile.value(1).trimmed();
                int wert = 0;
                if (befehl == QStringLiteral("zoom")) {
                    wert = (w == QStringLiteral("+1") || w == QStringLiteral("1")
                            || w == QStringLiteral("in")) ? 1
                         : (w == QStringLiteral("-1") || w == QStringLiteral("out")) ? -1 : 0;
                } else if (befehl != QStringLiteral("solo")) {
                    wert = (w == QStringLiteral("1") || w.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0
                            || w.compare(QStringLiteral("on"), Qt::CaseInsensitive) == 0) ? 1
                         : (w == QStringLiteral("0") || w.compare(QStringLiteral("false"), Qt::CaseInsensitive) == 0
                            || w.compare(QStringLiteral("off"), Qt::CaseInsensitive) == 0) ? 0 : -1;
                }
                QString grund;
                if (id.isEmpty()) { grund = QStringLiteral("kein Kiwi"); }
                else if (befehl == QStringLiteral("zoom") ? wert == 0 : wert < 0) { grund = QStringLiteral("falscher Wert"); }
                else if (!m_kiwiStreifenZiel) { grund = QStringLiteral("keine Kiwis"); }
                else {
                    bool bekannt = false;
                    if (m_kiwiStreifenQuelle) {
                        for (const KiwiStreifen& k : m_kiwiStreifenQuelle()) {
                            if (k.id == id) { bekannt = true; break; }
                        }
                    }
                    grund = bekannt ? m_kiwiStreifenZiel(befehl, id, wert)
                                    : QStringLiteral("kein solcher Streifen");
                }
                session->sendQueue.push(TciSendQueue::Priority::Control, grund.isEmpty()
                    ? QStringLiteral("kiwi_ok:%1,%2;").arg(befehl, TciFeld::sicher(id))
                    : QStringLiteral("kiwi_err:%1,%2,%3;").arg(befehl, TciFeld::sicher(id),
                                                               TciFeld::sicher(grund, 200)));
                if (grund.isEmpty()) { kiwiStreifenGeaendert(); }
                return;
            }
        }

        // ── Die Antenne (2026-11-29) ────────────────────────────────────────
        //
        //     antenna:<trx>;            -> antenna_ist:<trx>,<rx>,<tx>;
        //     antenna_list:;            -> antenna_list:<rx1|rx2|..>,<tx1|tx2|..>;
        //     antenna_rx:<trx>,<name>;  -> antenna_ok:rx,<trx>,<name>;
        //     antenna_tx:<trx>,<name>;  -> antenna_ok:tx,<trx>,<name>;
        //                               oder antenna_err:<trx>,<grund>;
        //
        // Fuer die App: die Antenne wechseln wie mit den Pillen ANT1..ANT4
        // der Kopfleiste. Geschrieben wird in die SCHEIBE
        // (SliceModel::setRxAntenna/setTxAntenna), nicht ins Geraet --
        // dieselbe Stelle, die Kopfleiste und RX-Panel benutzen. Von dort
        // geht es an der Flex als `slice set <n> rxant=` hinaus
        // (MainWindow_Flex), an einem OpenHPSDR-Geraet ueber die
        // Alex-Tabelle des Bandes (RadioModel). Ein zweiter Weg hier waere
        // eine zweite Wahrheit.
        //
        // Nur Namen aus `antenna_list:` werden angenommen. Die Liste ist
        // die des GERAETS: die Flex nennt ihre selbst (`ant_list=`), dort
        // gibt es kein ANT3/ANT4 -- und ANT4 wuerde am Alex still auf ANT1
        // abgebildet. Eine Antenne, die es nicht gibt, ist ein Nein mit
        // Grund, kein stilles Ja.
        //
        // Die SENDEantenne wird waehrend des Sendens (MOX, TUNE) NICHT
        // umgeschaltet: ein Relais, das unter Leistung schaltet, brennt,
        // und die Endstufe sieht fuer einen Augenblick keine Last. Die
        // Antwort sagt das, damit die App es zeigen kann. Die
        // Empfangsantenne darf wechseln.
        //
        // Abfragen und Stellen genuegt die Anmeldung, wie bei Band und
        // Betriebsart.
        {
            const QString t = trimmed;
            const bool istAbfrage =
                t.compare(QStringLiteral("antenna"), Qt::CaseInsensitive) == 0
                || t.startsWith(QStringLiteral("antenna:"), Qt::CaseInsensitive);
            const bool istListe =
                t.compare(QStringLiteral("antenna_list"), Qt::CaseInsensitive) == 0
                || t.startsWith(QStringLiteral("antenna_list:"), Qt::CaseInsensitive);
            const bool istRx =
                t.startsWith(QStringLiteral("antenna_rx:"), Qt::CaseInsensitive);
            const bool istTx =
                t.startsWith(QStringLiteral("antenna_tx:"), Qt::CaseInsensitive);

            if (istAbfrage || istListe || istRx || istTx) {
                auto antwort = [&](const QString& zeile) {
                    session->sendQueue.push(TciSendQueue::Priority::Control, zeile);
                };
                if (!session->authenticated) { return; }

                if (istListe) {
                    antwort(antennenListenZeile(m_model));
                    return;
                }

                const QStringList felder = t.contains(QLatin1Char(':'))
                    ? t.section(QLatin1Char(':'), 1).split(QLatin1Char(','))
                    : QStringList{};
                bool ok = true;
                const QString trxText = felder.value(0).trimmed();
                const int trx = trxText.isEmpty() ? 0 : trxText.toInt(&ok);
                const QList<SliceModel*> sl =
                    m_model ? m_model->slices() : QList<SliceModel*>{};
                SliceModel* scheibe =
                    (ok && trx >= 0 && trx < TciProtocol::kExposedReceiverCount
                     && trx < sl.size()) ? sl.at(trx) : nullptr;
                const int trxZahl = ok ? trx : 0;
                if (!scheibe) {
                    antwort(QStringLiteral("antenna_err:%1,kein empfaenger;").arg(trxZahl));
                    return;
                }

                if (istAbfrage) {
                    antwort(antennenIstZeile(scheibe, trx));
                    return;
                }

                const bool senden = istTx;
                const QString gewuenscht =
                    TciFeld::sicher(felder.value(1).trimmed());
                // Gegen die Liste des Geraets, ohne Ruecksicht auf Gross-
                // und Kleinschreibung; gestellt wird der Name, wie das
                // Geraet ihn schreibt.
                QString name;
                const QStringList moeglich =
                    m_model ? m_model->verfuegbareAntennen(senden) : QStringList{};
                for (const QString& n : moeglich) {
                    if (n.compare(gewuenscht, Qt::CaseInsensitive) == 0) { name = n; break; }
                }
                if (name.isEmpty()) {
                    antwort(QStringLiteral("antenna_err:%1,%2;")
                                .arg(trx)
                                .arg(moeglich.isEmpty()
                                         ? QStringLiteral("keine umschaltung")
                                         : QStringLiteral("unbekannte antenne %1")
                                               .arg(gewuenscht)));
                    return;
                }

                if (senden) {
                    const bool sendetGerade = m_model
                        && (m_model->mox() || m_model->isTune()
                            || m_model->radioStatus().isTransmitting());
                    if (sendetGerade) {
                        qCInfo(lcTci) << "TciServer: Sendeantenne" << name
                                      << "von" << session->peer
                                      << "abgelehnt — es wird gesendet";
                        antwort(QStringLiteral("antenna_err:%1,senden laeuft;").arg(trx));
                        return;
                    }
                    scheibe->setTxAntenna(name);
                } else {
                    scheibe->setRxAntenna(name);
                }
                qCInfo(lcTci) << "TciServer:" << (senden ? "TX" : "RX")
                              << "-Antenne" << name << "fuer Empfaenger" << trx
                              << "von" << session->peer;
                antwort(QStringLiteral("antenna_ok:%1,%2,%3;")
                            .arg(senden ? QStringLiteral("tx") : QStringLiteral("rx"))
                            .arg(trx)
                            .arg(name));
                return;
            }
        }

        // ── Eigener Locator (2026-12-09) ───────────────────────────────────
        //
        //     station_grid:;       -> station_grid:<locator>;   (leer = nicht gesetzt)
        //     station_grid:<loc>;  -> setzt ihn (seit 2026-12-11), dann dieselbe Antwort
        //
        // Fuer den Globus der App (Rotor/Log ⚙ „Show the globe“): die Kugel
        // am Mac setzt HOME aus demselben Schluessel (RotorLogbookPanel::
        // updateGlobeFromLocators, kMyGridKey = StationGridSquare). Nur lesen.
        {
            const QString t = trimmed;
            if (t.compare(QStringLiteral("station_grid"), Qt::CaseInsensitive) == 0
                || t.startsWith(QStringLiteral("station_grid:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                // Setzen (2026-12-11): `station_grid:<loc>;` wie „Your
                // locator…" im ⚙-Menue des Rotor/Log-Panels. Nur ein
                // gueltiger Locator (4 oder 6 Zeichen); sonst bleibt der alte
                // und die Antwort nennt ihn. Leer = nur abfragen, wie bisher.
                const QString arg = t.section(QLatin1Char(':'), 1).trimmed().toUpper();
                if (!arg.isEmpty() && (arg.size() == 4 || arg.size() == 6)
                    && isValidGridSquare(arg)) {
                    if (m_eigenerLocatorZiel) { m_eigenerLocatorZiel(arg); }
                    else { AppSettings::instance().setValue(QStringLiteral("StationGridSquare"), arg); }
                }
                const QString g = TciFeld::sicher(AppSettings::instance()
                    .value(QStringLiteral("StationGridSquare"), QString{}).toString(), 10).toUpper();
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("station_grid:%1;").arg(g));
                return;
            }
        }

        // ── Gelernte Rotorziele (2026-12-08) ───────────────────────────────
        //
        //     rotor_ziele:;  -> rotor_ziele_ist:<name1>,<grad1>,...,<name4>,
        //                        <grad4>,<park>;
        //
        // Die vier Ziele und Park aus dem Rechtsklick-Menue des Rotor/Log-
        // Panels (RotorLogbookPanel::buildAimMenu, RotorPreset%1Label/Deg,
        // RotorParkDeg). Leer = nicht gelernt. Nur lesen -- gelernt wird
        // weiter am Mac; gedreht nur ueber `rotor_to:` mit seiner Freigabe.
        {
            const QString t = trimmed;
            if (t.compare(QStringLiteral("rotor_ziele"), Qt::CaseInsensitive) == 0
                || t.startsWith(QStringLiteral("rotor_ziele:"), Qt::CaseInsensitive)) {
                if (!session->authenticated) { return; }
                AppSettings& st = AppSettings::instance();
                QStringList f;
                for (int i = 1; i <= 4; ++i) {
                    f << TciFeld::sicher(st.value(QStringLiteral("RotorPreset%1Label").arg(i), QString{}).toString(), 40)
                      << TciFeld::sicher(st.value(QStringLiteral("RotorPreset%1Deg").arg(i), QString{}).toString(), 8);
                }
                f << TciFeld::sicher(st.value(QStringLiteral("RotorParkDeg"), QString{}).toString(), 8);
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("rotor_ziele_ist:%1;").arg(f.join(QLatin1Char(','))));
                return;
            }
        }

        {
            const QString t = trimmed;
            if (t.startsWith(QStringLiteral("rotor_peilung:"), Qt::CaseInsensitive)) {
                auto antwort = [&](const QString& zeile) {
                    session->sendQueue.push(TciSendQueue::Priority::Control, zeile);
                };
                if (!session->authenticated) { return; }
                const QString ruf =
                    TciFeld::sicher(t.mid(14).section(QLatin1Char(','), 0, 0)).toUpper();
                DxccColorProvider* dxcc = m_model ? m_model->dxccColorProvider() : nullptr;
                // Ein Locator braucht kein cty.dat -- dann genuegt ein leeres.
                if (!dxcc && !RufPeilung::istLocator(ruf)) {
                    antwort(QStringLiteral("rotor_peilung_err:%1,kein cty.dat;").arg(ruf));
                    return;
                }
                static const CtyDatParser kOhneCty;
                const RufPeilung::Ergebnis e = RufPeilung::rechne(
                    dxcc ? dxcc->ctyDat() : kOhneCty, ruf,
                    AppSettings::instance().value(QStringLiteral("StationGridSquare"),
                                                  QString{}).toString());
                if (!e.ok) {
                    antwort(QStringLiteral("rotor_peilung_err:%1,%2;")
                                .arg(ruf, TciFeld::sicher(e.grund)));
                    return;
                }
                RotorController* rot = m_model ? m_model->rotor() : nullptr;
                const bool kurzFrei = rot && rot->zielErlaubt(e.kurzGrad);
                const bool langFrei = rot && rot->zielErlaubt(e.langGrad);
                antwort(QStringLiteral("rotor_peilung:%1,%2,%3,%4,%5,%6,%7,%8;")
                            .arg(ruf)
                            .arg(e.kurzGrad, 0, 'f', 1)
                            .arg(qRound(e.km))
                            .arg(TciFeld::sicher(e.land))
                            .arg(e.langGrad, 0, 'f', 1)
                            .arg(kurzFrei ? 1 : 0)
                            .arg(langFrei ? 1 : 0)
                            .arg(e.ausLocator ? QStringLiteral("locator")
                                              : QStringLiteral("land")));
                return;
            }
        }

        {
            QString t = trimmed;
            const bool istAbfrage =
                t.compare(QStringLiteral("rotor"), Qt::CaseInsensitive) == 0
                || t.startsWith(QStringLiteral("rotor:"), Qt::CaseInsensitive);
            const bool istDrehen =
                t.startsWith(QStringLiteral("rotor_to:"), Qt::CaseInsensitive);
            const bool istHalt =
                t.compare(QStringLiteral("rotor_stop"), Qt::CaseInsensitive) == 0
                || t.startsWith(QStringLiteral("rotor_stop:"), Qt::CaseInsensitive);

            if (istAbfrage || istDrehen || istHalt) {
                auto antwort = [&](const QString& zeile) {
                    session->sendQueue.push(TciSendQueue::Priority::Control,
                                            zeile);
                };
                if (!session->authenticated) { return; }

                RotorController* rot = m_model ? m_model->rotor() : nullptr;
                if (!rot) {
                    // "Es gibt hier keinen Rotor" ist eine andere Auskunft
                    // als "er steht auf 0 Grad". Nur eine davon heisst:
                    // such nicht weiter.
                    antwort(QStringLiteral("rotor_err:kein rotor;"));
                    return;
                }

                if (istAbfrage) {
                    // Name statt Nummer -- Begruendung am Kopf dieses Blocks.
                    // Vorbelegt mit "unbekannt": kommt ein neuer Zustand
                    // dazu, geht ein NAME hinaus, den die Gegenseite nicht
                    // kennt -- und das sieht man. Ein leeres Feld sähe wie
                    // ein Formfehler aus, eine falsche Nummer wie eine
                    // Auskunft.
                    QString zustand = QStringLiteral("unbekannt");
                    switch (rot->state()) {
                    case RotorController::State::Disconnected:
                        zustand = QStringLiteral("getrennt");  break;
                    case RotorController::State::Connecting:
                        zustand = QStringLiteral("verbindet"); break;
                    case RotorController::State::Idle:
                        zustand = QStringLiteral("bereit");    break;
                    case RotorController::State::Moving:
                        zustand = QStringLiteral("dreht");      break;
                    case RotorController::State::Error:
                        zustand = QStringLiteral("fehler");     break;
                    }
                    // Kein `default:` oben, damit -Wswitch einen neuen
                    // Zustand beim Uebersetzen anmerkt. Ein Fehler ist es
                    // nicht -- der Baum uebersetzt ohne -Werror --, darum
                    // traegt die Vorbelegung oben den zweiten Riegel.
                    // Feld 4 (2026-12-08): die Beschreibung des Rotors, wie
                    // sie die Statuszeile des Rotor/Log-Panels nennt
                    // („Rotator connected — %1"). Alte Gegenstellen lesen
                    // nur die ersten drei Felder.
                    // Feld 5: die letzte Fehlermeldung des Rotors
                    // („Rotator: %1" am Mac), leer, solange keine kam.
                    antwort(QStringLiteral("rotor_ist:%1,%2,%3,%4,%5;")
                                .arg(rot->azimuth(), 0, 'f', 1)
                                .arg(zustand)
                                .arg(rot->hasFreshPosition() ? 1 : 0)
                                .arg(TciFeld::sicher(rot->description(), 60),
                                     TciFeld::sicher(rot->letzterFehler(), 160)));
                    return;
                }

                // Ab hier wird gedreht -- und dafuer gilt die Freigabe.
                if (giltAlsNetz(*session) && !remoteRotorAllowed()) {
                    qCWarning(lcTci)
                        << "TciServer: Rotorbefehl von" << session->peer
                        << "abgelehnt — Drehen aus dem Netz ist abgeschaltet"
                        << "(TciAllowRemoteRotor)";
                    antwort(QStringLiteral("rotor_err:nicht freigegeben;"));
                    return;
                }

                if (istHalt) {
                    rot->stop();
                    qCInfo(lcTci) << "TciServer: Rotor angehalten von"
                                  << session->peer;
                    antwort(QStringLiteral("rotor_ok:stop;"));
                    return;
                }

                double grad = 0.0;
                if (!RotorPeilung::lies(t.mid(9), &grad)) {
                    // Keine brauchbare Zahl. NICHT auf 0 zurueckfallen --
                    // 0 Grad ist Nord, und die Antenne wuerde sich auf eine
                    // leere Zeile hin drehen.
                    antwort(QStringLiteral("rotor_err:peilung unbrauchbar;"));
                    return;
                }
                // Ausserhalb des eingestellten Drehbereichs dreht moveTo()
                // nicht (pruefeZiel) -- bis 2026-11-26 ging trotzdem
                // `rotor_ok` hinaus, und die App zeigte "angenommen" fuer
                // eine Antenne, die stehen blieb. Jetzt sagt es die Antwort.
                if (!rot->zielErlaubt(grad)) {
                    antwort(QStringLiteral("rotor_err:ausserhalb des drehbereichs;"));
                    return;
                }
                rot->moveTo(grad);
                qCInfo(lcTci) << "TciServer: Rotor auf" << grad << "Grad von"
                              << session->peer;
                antwort(QStringLiteral("rotor_ok:%1;").arg(grad, 0, 'f', 1));
                return;
            }
        }

        // ── Sendesperre für das Netz, Stelle 3 von 3 (2026-09-30) ───────────
        //
        // `tune:N,true` startet den Abstimmträger — der geht auf die Antenne
        // wie jedes andere Senden. Es lief an den beiden anderen Sperren
        // vorbei, weil es in TciProtocol behandelt wird und das die Sitzung
        // nicht kennt: dort ist nicht zu sehen, ob ein Befehl von Loopback
        // oder aus dem Netz kommt.
        //
        // Gefunden bei der Durchsicht vor dem ersten Livetest an einem echten
        // Gerät, und zwar genau deshalb, weil der Abstimmträger die Stelle
        // ist, an der man beim Nachdenken über „senden" zuletzt hinschaut:
        // er heisst nicht so, aber er ist es.
        {
            QString t = trimmed;
            if (t.startsWith(QStringLiteral("tune:"), Qt::CaseInsensitive)) {
                const QStringList a = t.mid(5).split(QLatin1Char(','));
                const bool willTune = a.size() >= 2 &&
                    a.at(1).trimmed().compare(QLatin1String("true"),
                                              Qt::CaseInsensitive) == 0;
                // Ausdrueckliches Abschalten — alles andere (Abfrage ohne
                // Argument, Tippfehler) ist KEIN Abschalten und darf die
                // Buchfuehrung nicht anfassen.
                const bool willTuneAus = a.size() >= 2 &&
                    a.at(1).trimmed().compare(QLatin1String("false"),
                                              Qt::CaseInsensitive) == 0;
                if (willTune && giltAlsNetz(*session) && !remoteTxAllowed()) {
                    qCWarning(lcTci)
                        << "TciServer: Abstimmträger von" << session->peer
                        << "abgelehnt — Senden aus dem Netz ist nicht"
                        << "freigegeben (TciAllowRemoteTx)";
                    sendeAblehnung(session, QStringLiteral("nicht freigegeben"));
                    return;
                }

                // ── Besitzer, Wachhund, Sendezeit-Deckel (2026-09-30) ───────
                //
                // Bis hierher war der Abstimmträger der einzige Sendeweg OHNE
                // diese drei Netze. Sie hängen alle an `m_moxOwner`, und den
                // setzte nur der `trx:`-Weg: onClientDisconnected() entkeyt
                // nur bei `m_moxOwner.data() == ws`, onTxTimeCapExpired()
                // steigt bei `m_moxOwner.isNull()` sofort aus. Ein Träger vom
                // Telefon stand also unbegrenzt auf der Antenne, sobald das
                // WLAN abriss oder iOS die Seite einfror — und das Modell hat
                // keine eigene Zeitgrenze für Tune.
                //
                // handfunke/README.md versprach ausdrücklich das Gegenteil
                // („ganz gleich welcher Client ihn getastet hat"). Genau diese
                // Zusage macht das Freigeben von TciAllowRemoteTx vertretbar,
                // also muss sie stimmen.
                //
                // Gleiche Buchführung wie im `trx:`-Zweig weiter unten, damit
                // beide Sendewege dieselben Netze haben.
                if (willTune) {
                    if (m_moxOwner.data() != ws) { m_ownerPingsUnanswered = 0; }
                    m_moxOwner = ws;
                    startKeyedWatchdog();
                } else if (willTuneAus && !m_moxOwner.isNull()
                           && m_moxOwner.data() == ws) {
                    // Nur bei AUSDRUECKLICHEM `tune:N,false` loslassen, und
                    // auch dann nur, wenn das Geraet danach wirklich nicht
                    // mehr sendet.
                    //
                    // Beide Bedingungen sind Nachbesserungen vom selben Tag,
                    // gefunden bei der Durchsicht der eigenen Reparatur:
                    //
                    //  1. Der Zweig griff vorher bei JEDEM tune-Rahmen, der
                    //     nicht `,true` war — also auch bei der reinen
                    //     Statusabfrage `tune:0;`, die ein fremder Client
                    //     voellig zu Recht schickt. Der Verteiler laesst den
                    //     Traeger dabei stehen (TciProtocol.cpp: ein Argument
                    //     ist der Abfragepfad), die Buchfuehrung gab ihn aber
                    //     frei.
                    //
                    //  2. Die Bedingung lautete `mox() && !isTune()` und war
                    //     damit WAEHREND des Abstimmtraegers immer falsch —
                    //     `isTune()` ist ja gerade dann wahr. Losgelassen
                    //     wurde also genau in dem Zustand, den zu sichern der
                    //     ganze Block da ist. Richtig ist `mox() || isTune()`:
                    //     sendet das Geraet in IRGENDEINER Form, bleibt der
                    //     Besitzer stehen.
                    //
                    // Zusammen hoben die beiden den Fix vom selben Tag wieder
                    // auf: nach einem `tune:0;` mitten im Traeger lief der
                    // Sender ohne Wachhund, ohne Deckel und ohne Besitzer —
                    // genau der Zustand, den der Kommentar oben zu schliessen
                    // behauptet.
                    const bool sendetNoch = !m_model.isNull()
                                            && (m_model->mox() || m_model->isTune());
                    if (!sendetNoch) {
                        m_moxOwner = nullptr;
                        stopKeyedWatchdog();
                    }
                }
            }
        }

        // ── spectrum_start / spectrum_stop (Longpath-eigen) ─────────────────
        //
        //   spectrum_start:<rx>[,<punkte>[,<bilder je sekunde>]]
        //   spectrum_stop:<rx>
        //
        // Nicht Teil von TCI. Ein fremder Server kennt es nicht und ein
        // fremder Client fordert es nie an — beide merken davon nichts, weil
        // unbekannte Namen ohnehin antwortlos verworfen werden. Der Gegenwert
        // ist groß: gemessen 404 kB/s für rohes I/Q bei 48 kHz gegen rund
        // 27 kB/s für ein fertiges Spektrum.
        //
        // Die Punktzahl kommt vom CLIENT, nicht vom Server: nur er weiß, wie
        // breit sein Bildschirm ist. Genau das ist der Hebel — nicht härter zu
        // komprimieren, sondern gar nicht erst mehr zu schicken, als gezeigt
        // werden kann.
        if (trimmed.startsWith(kSpecStart)) {
            const QStringList args =
                trimmed.mid(kSpecStart.size()).split(QLatin1Char(','));
            bool ok = false;
            const int rx = args.value(0).trimmed().toInt(&ok);

            // Nur Empfaenger 0 (2026-09-30). RadioModel haelt EINE FFTEngine
            // (RadioModel.h:900), und die traegt eine feste Empfaengernummer,
            // die sie in jedes fftReady schreibt. Fuer rx 1 kann also nie ein
            // Bild entstehen.
            //
            // Bis heute wurde `spectrum_start:1` trotzdem bestaetigt. Das war
            // schlimmer als eine Ablehnung: der Client nimmt die Bestaetigung
            // als Zusage, laesst darum seinen Rueckfall auf rohes I/Q liegen
            // und wartet dann fuer immer auf Bilder, die nie kommen — mit
            // schwarzem Wasserfall und ohne jeden Hinweis, woran es liegt.
            //
            // Schweigen ist hier die ehrliche Antwort: unbekannte und
            // abgelehnte Befehle werden in TCI antwortlos verworfen, und
            // genau daran erkennt ein Client, dass er den anderen Weg nehmen
            // muss. Kommen eines Tages mehrere FFTEngines, gehoert diese
            // Schranke erweitert statt entfernt.
            if (ok && rx != 0) {
                qCInfo(lcTci) << "TciServer: spectrum_start fuer rx" << rx
                              << "abgelehnt — es gibt nur einen Spektrum-Abgriff,"
                              << "peer" << session->peer;
                return;
            }

            if (ok && rx >= 0 && rx <= 1) {
                if (args.size() >= 2) {
                    bool ok2 = false;
                    const int p = args.at(1).trimmed().toInt(&ok2);
                    // 64..1024: darunter ist es kein Spektrum mehr, darüber
                    // kann kein Handy es zeigen.
                    if (ok2) { session->spectrumPoints = std::clamp(p, 64, 1024); }
                }
                if (args.size() >= 3) {
                    bool ok3 = false;
                    const int f = args.at(2).trimmed().toInt(&ok3);
                    if (ok3) { session->spectrumFps = std::clamp(f, 1, 30); }
                }
                if (args.size() >= 4) {
                    // Vierter Wert: die gewuenschte Bandbreite in Hertz.
                    // 0 heisst "alles", sonst ein mittiger Ausschnitt.
                    // Begruendung an TciClientSession::spectrumSpanHz.
                    bool ok4 = false;
                    const int hz = args.at(3).trimmed().toInt(&ok4);
                    if (ok4) {
                        session->spectrumSpanHz =
                            (hz <= 0) ? 0 : std::clamp(hz, 2000, 1000000);
                    }
                }
                if (!session->spectrumEnabled.contains(rx)) {
                    session->spectrumEnabled.insert(rx);
                    qCInfo(lcTci) << "TciServer: Spektrum abonniert rx" << rx
                                  << session->spectrumPoints << "Punkte,"
                                  << session->spectrumFps << "B/s, peer"
                                  << session->peer;
                }
                // Bestätigung mit den TATSÄCHLICH gültigen Werten, nicht mit
                // den gewünschten — der Client soll wissen, worauf geklemmt
                // wurde, statt es zu raten.
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("spectrum_start:%1,%2,%3;")
                        .arg(rx).arg(session->spectrumPoints).arg(session->spectrumFps));
            }
        } else if (trimmed.startsWith(kSpecStop)) {
            bool ok = false;
            const int rx = trimmed.mid(kSpecStop.size()).trimmed().toInt(&ok);
            if (ok && rx >= 0 && rx <= 1) {
                if (session->spectrumEnabled.remove(rx)) {
                    qCInfo(lcTci) << "TciServer: Spektrum abbestellt rx" << rx
                                  << "peer" << session->peer;
                }
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("spectrum_stop:%1;").arg(rx));
            }
        } else
        if (trimmed.startsWith(kAudioStart)) {
            bool ok = false;
            const int rx = trimmed.mid(kAudioStart.size()).trimmed().toInt(&ok);
            if (ok && rx >= 0 && rx <= 1) {
                handleAudioSubscribe(session, rx);
                // Phase 26 review finding #2: send confirmation echo.
                // From Thetis TCIServer.cs:5891-5906 [v2.10.3.13] —
                // handleAudioStart calls sendAudioStartStop(rx, true) after
                // adding rx to m_audioStreamEnabled.  Confirmation verb matches
                // the incoming command verb exactly.
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("audio_start:%1;").arg(rx));
            }
        } else if (trimmed.startsWith(kAudioStop)) {
            bool ok = false;
            const int rx = trimmed.mid(kAudioStop.size()).trimmed().toInt(&ok);
            if (ok && rx >= 0 && rx <= 1) {
                handleAudioUnsubscribe(session, rx);
                // Phase 26 review finding #2: send confirmation echo.
                // From Thetis TCIServer.cs:5891-5906 [v2.10.3.13] —
                // handleAudioStart calls sendAudioStartStop(rx, false) after
                // removing rx from m_audioStreamEnabled.
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("audio_stop:%1;").arg(rx));
            }
        } else if (trimmed.startsWith(kIqStart)) {
            // Phase 18 Task 18.1: promote iq_start:N; stub to real per-client
            // IQ subscription tracking.  Mirrors audio_start handling above.
            // From Thetis TCIServer.cs:5022-5025 [v2.10.3.13] — iq_start/stop
            // update m_iqStreamEnabled per-listener.
            bool ok = false;
            const int rx = trimmed.mid(kIqStart.size()).trimmed().toInt(&ok);
            if (ok && rx >= 0 && rx <= 1) {
                if (!session->iqStreamEnabled.contains(rx)) {
                    session->iqStreamEnabled.insert(rx);
                    qCInfo(lcTci) << "TciServer: IQ stream subscribed rx" << rx
                                  << "peer" << session->peer;
                }
                // Phase 26 review finding #2: send confirmation echo.
                // From Thetis TCIServer.cs:5797-5813 [v2.10.3.13] —
                // handleIQStart calls sendIQStartStop(rx, true) after updating
                // m_iqStreamEnabled.
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("iq_start:%1;").arg(rx));
            }
        } else if (trimmed.startsWith(kIqStop)) {
            bool ok = false;
            const int rx = trimmed.mid(kIqStop.size()).trimmed().toInt(&ok);
            if (ok && rx >= 0 && rx <= 1) {
                if (session->iqStreamEnabled.remove(rx)) {
                    qCInfo(lcTci) << "TciServer: IQ stream unsubscribed rx" << rx
                                  << "peer" << session->peer;
                }
                // Phase 26 review finding #2: send confirmation echo.
                // From Thetis TCIServer.cs:5797-5813 [v2.10.3.13] —
                // handleIQStart calls sendIQStartStop(rx, false) after removing
                // from m_iqStreamEnabled.
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("iq_stop:%1;").arg(rx));
            }
        }

        // Phase 26 review finding #1: audio config commands must write the
        // per-client session struct so the drain loop picks up negotiated
        // parameters.  TciProtocol handlers update the shared RadioModel (for
        // backward-compat with protocol-level tests) but cannot see per-client
        // state; this interceptor is the authoritative write path.
        //
        // From Thetis TCIServer.cs:5740-5795 [v2.10.3.13] — handleAudioSampleRate.
        // From Thetis TCIServer.cs:5908-5934 [v2.10.3.13] — handleAudioStreamSampleType.
        // From Thetis TCIServer.cs:5935-5949 [v2.10.3.13] — handleAudioStreamChannels.
        // From Thetis TCIServer.cs:5951-5982 [v2.10.3.13] — handleAudioStreamSamples.
        {
            const QString kAudioSampleRate      = QStringLiteral("audio_samplerate:");
            const QString kAudioStreamSamples   = QStringLiteral("audio_stream_samples:");
            const QString kAudioStreamChannels  = QStringLiteral("audio_stream_channels:");
            const QString kAudioStreamSampleType = QStringLiteral("audio_stream_sample_type:");

            if (trimmed.startsWith(kAudioSampleRate)) {
                // From Thetis TCIServer.cs:5740-5795 [v2.10.3.13]:
                // Thetis comment: "// we can't change the H/W sample rate here"
                // — it echoes back whatever the client requests.
                //
                // Phase 3J-1 review P1.2: bound the accepted range to [8000,
                // 384000].  The drain path uses a fixed-size output buffer sized
                // for kMaxDrainSamples * 8 = 2048*2*8 = 32768 floats, which gives
                // exactly 8x upsample headroom (384000 / 48000 = 8).  A client
                // that sends audio_samplerate:1000000; would overflow that buffer
                // (1000000/48000 ≈ 20.8x) with no guard.  Silently ignore values
                // outside [8000, 384000] — do NOT echo confirmation for out-of-
                // range values (callers like WSJT-X re-send until they see the
                // echo; rejecting out-of-range is the safe failure mode).
                //
                // kMinAudioSampleRate 8000: lowest practical monaural rate;
                //   matches WDSP resample lower-bound.
                // kMaxAudioSampleRate 384000: highest HPSDR audio rate; 8x input.
                constexpr int kMinAudioSampleRate = 8000;
                constexpr int kMaxAudioSampleRate = 384000;

                bool ok = false;
                const int sr = trimmed.mid(kAudioSampleRate.size()).trimmed().toInt(&ok);
                if (!ok || sr < kMinAudioSampleRate || sr > kMaxAudioSampleRate) {
                    qCWarning(lcTci) << "TciServer: rejecting out-of-range audio_samplerate="
                                     << (ok ? sr : -1) << "peer" << session->peer;
                    // Do not write session->audioSampleRate; do not echo confirmation.
                } else {
                    session->audioSampleRate = sr;
                    qCInfo(lcTci) << "TciServer: session audioSampleRate set to" << sr
                                  << "peer" << session->peer;
                    // Recreate the resampler for any active audio subscriptions,
                    // since the target rate has changed.  Destroy old, rebuild.
                    for (int rx : session->audioStreamEnabled) {
                        // Beide Kanäle neu — siehe audioResamplers in
                        // TciClientSession.h.
                        for (int ch = 0; ch < 2; ++ch) {
                            const int key = TciClientSession::resamplerKey(rx, ch);
                            auto rIt = session->audioResamplers.find(key);
                            if (rIt != session->audioResamplers.end()) {
                                destroy_resampleFV(rIt.value());
                                session->audioResamplers.erase(rIt);
                            }
                            void* newResampler = create_resampleFV(48000, sr);
                            if (newResampler) {
                                session->audioResamplers.insert(key, newResampler);
                            }
                        }
                    }
                }
            } else if (trimmed.startsWith(kAudioStreamSamples)) {
                // From Thetis TCIServer.cs:5951-5982 [v2.10.3.13]:
                // Range [100..2048]; values outside range silently ignored.
                bool ok = false;
                const int n = trimmed.mid(kAudioStreamSamples.size()).trimmed().toInt(&ok);
                if (ok && n >= 100 && n <= 2048) {
                    session->audioStreamSamples = n;
                    session->audioStreamSamplesExplicitlySet = true;
                    qCInfo(lcTci) << "TciServer: session audioStreamSamples set to" << n
                                  << "peer" << session->peer;
                }
            } else if (trimmed.startsWith(kAudioStreamChannels)) {
                // From Thetis TCIServer.cs:5935-5949 [v2.10.3.13]:
                // Accepts 1 (mono) or 2 (stereo); ignores other values.
                bool ok = false;
                const int n = trimmed.mid(kAudioStreamChannels.size()).trimmed().toInt(&ok);
                if (ok && (n == 1 || n == 2)) {
                    session->audioStreamChannels = n;
                    qCInfo(lcTci) << "TciServer: session audioStreamChannels set to" << n
                                  << "peer" << session->peer;
                }
            } else if (trimmed.startsWith(kAudioStreamSampleType)) {
                // From Thetis TCIServer.cs:5908-5934 [v2.10.3.13]:
                // Valid: "int16", "int24", "int32", "float32".  Defaults to float32.
                // int enum encoding: 0=int16, 1=int24, 2=int32, 3=float32.
                const QString typeStr = trimmed.mid(kAudioStreamSampleType.size()).trimmed().toLower();
                int typeInt = -1;
                if (typeStr == QStringLiteral("int16"))   { typeInt = 0; }
                else if (typeStr == QStringLiteral("int24"))  { typeInt = 1; }
                else if (typeStr == QStringLiteral("int32"))  { typeInt = 2; }
                else if (typeStr == QStringLiteral("float32")) { typeInt = 3; }
                // Longpath-eigen, siehe TciSampleType::MuLaw8: ein Byte je
                // Abtastung, halbiert den Tonstrom gegenueber Int16.
                else if (typeStr == QStringLiteral("mulaw8")) { typeInt = 101; }

                if (typeInt < 0) {
                    // ABWEICHUNG von Thetis (TCIServer.cs:5908-5934
                    // [v2.10.3.13]), das bei unbekanntem Namen stillschweigend
                    // auf float32 faellt.
                    //
                    // Hier nicht: float32 ist das TEUERSTE Format, und ein
                    // Tippfehler im Client machte den Tonstrom damit achtmal
                    // so gross, ohne dass irgendwo etwas davon stuende. Fuer
                    // ein Telefon an einer Mobilfunkleitung ist das der
                    // falsche Ausgang aus einem Fehler. Der bisherige Wert
                    // bleibt stehen, und im Protokoll steht, was los war.
                    qCWarning(lcTci) << "TciServer: audio_stream_sample_type"
                                     << typeStr << "unbekannt — es bleibt bei"
                                     << session->audioSampleType
                                     << "peer" << session->peer;
                } else {
                    session->audioSampleType = typeInt;
                }
                qCInfo(lcTci) << "TciServer: session audioSampleType set to" << typeStr
                              << "(" << session->audioSampleType << ")"
                              << "peer" << session->peer;

                // ── Hier ist Schluss (2026-09-30) ───────────────────────────
                //
                // Der Befehl darf NICHT an TciProtocol weiterlaufen. Dort
                // (handleAudioStreamSampleTypeCommand) kennt man nur die vier
                // TCI-Namen, faellt bei allem anderen auf float32, setzt damit
                // das GLOBALE RadioModel und echot float32 an ALLE Clients.
                //
                // Zwei Schaeden. Erstens ein falsches Echo: am 2026-09-30 live
                // gemessen kamen Rahmen mit Probentyp 101 (mu-law) an,
                // waehrend das Echo "float32" sagte — der Client schaltete
                // daraufhin selbst auf int16 zurueck, und der billige Ton kam
                // nie zum Einsatz. Zweitens, und schwerer: ein Client, der
                // mulaw8 anfordert, haette damit das globale Format verstellt
                // und einem gleichzeitig laufenden WSJT-X das Tonformat unter
                // den Fuessen weggezogen.
                //
                // Das Format gehoert in Longpath der SITZUNG, nicht dem
                // Programm — anders als in Thetis, wo ein Server einen
                // Zustand hat. Diese Abweichung war schon da (audioSampleType
                // steht in TciClientSession); sie wird hier nur zu Ende
                // gefuehrt. Also: selbst bestaetigen, mit dem Wert, der fuer
                // DIESE Verbindung gilt, und den Befehl schlucken.
                static const char* kNamen[] = {"int16", "int24", "int32", "float32"};
                const int st = session->audioSampleType;
                const QString name = (st >= 0 && st <= 3)
                                   ? QString::fromLatin1(kNamen[st])
                                   : (st == 101 ? QStringLiteral("mulaw8")
                                                : QStringLiteral("float32"));
                session->sendQueue.push(TciSendQueue::Priority::Control,
                    QStringLiteral("audio_stream_sample_type:%1;").arg(name));
                return;
            }
        }

        // Phase 19: sensor subscription — intercept rx_sensors_enable and
        // tx_sensors_enable before passing to TciProtocol dispatch.
        //
        // From Thetis TCIServer.cs:4449-4469 [v2.10.3.13] —
        // handleRxSensorsEnable / handleTxSensorsEnable.
        //
        // Wire format:
        //   rx_sensors_enable:true;          — enable with current interval
        //   rx_sensors_enable:true,200;      — enable at 200ms
        //   rx_sensors_enable:false;         — disable
        //   tx_sensors_enable:true[,ms];
        //   tx_sensors_enable:false;
        //
        // From Thetis: args[0] = true/false, args[1] (optional) = intervalMs.
        // If intervalMs is not parseable, the command is silently ignored
        // (matches Thetis handleRxSensorsEnable return-on-parse-fail).
        {
            const QString kRxSensEnable = QStringLiteral("rx_sensors_enable:");
            const QString kTxSensEnable = QStringLiteral("tx_sensors_enable:");

            // Shared helper: parses "true|false[,intervalMs]" and returns
            // false if parsing should be aborted (parse fail per Thetis).
            // From Thetis TCIServer.cs:4449-4469 [v2.10.3.13] — both
            // handleRxSensorsEnable and handleTxSensorsEnable share the
            // same parse shape: args[0]=bool, args[1]=optional int.
            auto parseSensorEnable = [](const QStringList& parts,
                                        int currentInterval,
                                        bool& outEnabled,
                                        int& outInterval) -> bool {
                if (parts.size() < 1 || parts.size() > 2) { return false; }
                const QString enableStr = parts.at(0).trimmed();
                if (enableStr.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0) {
                    outEnabled = true;
                } else if (enableStr.compare(QLatin1String("false"), Qt::CaseInsensitive) == 0) {
                    outEnabled = false;
                } else {
                    return false;  // not a valid bool — ignore per Thetis
                }
                outInterval = currentInterval;
                if (parts.size() == 2) {
                    bool ok = false;
                    const int parsed = parts.at(1).trimmed().toInt(&ok);
                    if (!ok) { return false; }  // intervalMs parse fail — ignore per Thetis
                    outInterval = parsed;
                }
                return true;
            };

            // Longpath-eigen (2026-11-26): `tx_alc_enable:true|false;` schaltet
            // die Zeile `tx_alc:` fuer diese Verbindung zu (siehe
            // TciSensorManager::formatTxAlc). Sie laeuft im Takt von
            // tx_sensors und nur, solange auch tx_sensors abonniert ist.
            const QString kTxAlcEnable = QStringLiteral("tx_alc_enable:");
            if (trimmed.startsWith(kTxAlcEnable)) {
                const QString w = trimmed.mid(kTxAlcEnable.size()).trimmed();
                if (w.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0) {
                    session->txAlcEnabled = true;
                } else if (w.compare(QLatin1String("false"), Qt::CaseInsensitive) == 0) {
                    session->txAlcEnabled = false;
                }
                return;
            }

            if (trimmed.startsWith(kRxSensEnable)) {
                // From Thetis TCIServer.cs:4449-4459 [v2.10.3.13] — handleRxSensorsEnable.
                const QStringList parts = trimmed.mid(kRxSensEnable.size())
                                              .split(QLatin1Char(','));
                bool enabled   = false;
                int intervalMs = session->rxSensorIntervalMs;
                if (parseSensorEnable(parts, intervalMs, enabled, intervalMs)) {
                    session->rxSensorsEnabled   = enabled;
                    session->rxSensorIntervalMs = intervalMs;

                    // Update the server-wide RX sensor timer interval to the
                    // minimum required across all clients (per Thetis server-level
                    // MinimumRequiredRxSensorInterval, TCIServer.cs:7571-7589).
                    QList<int> intervals;
                    for (auto sit = m_clients.cbegin(); sit != m_clients.cend(); ++sit) {
                        if (sit.value()->rxSensorsEnabled) {
                            intervals.append(sit.value()->rxSensorIntervalMs);
                        }
                    }
                    const int newInterval = TciSensorManager::minimumRequiredInterval(intervals);
                    if (m_rxSensorTimer->interval() != newInterval) {
                        m_rxSensorTimer->setInterval(newInterval);
                    }

                    qCInfo(lcTci) << "TciServer: rx_sensors_enable" << enabled
                                  << "intervalMs" << intervalMs
                                  << "peer" << session->peer;
                }
            } else if (trimmed.startsWith(kTxSensEnable)) {
                // From Thetis TCIServer.cs:4460-4469 [v2.10.3.13] — handleTxSensorsEnable.
                const QStringList parts = trimmed.mid(kTxSensEnable.size())
                                              .split(QLatin1Char(','));
                bool enabled   = false;
                int intervalMs = session->txSensorIntervalMs;
                if (parseSensorEnable(parts, intervalMs, enabled, intervalMs)) {
                    session->txSensorsEnabled   = enabled;
                    session->txSensorIntervalMs = intervalMs;

                    // Update the server-wide TX sensor timer interval to the
                    // minimum required across all clients (per Thetis server-level
                    // MinimumRequiredTxSensorInterval, TCIServer.cs:7591-7603).
                    QList<int> intervals;
                    for (auto sit = m_clients.cbegin(); sit != m_clients.cend(); ++sit) {
                        if (sit.value()->txSensorsEnabled) {
                            intervals.append(sit.value()->txSensorIntervalMs);
                        }
                    }
                    const int newInterval = TciSensorManager::minimumRequiredInterval(intervals);
                    if (m_txSensorTimer->interval() != newInterval) {
                        m_txSensorTimer->setInterval(newInterval);
                    }

                    qCInfo(lcTci) << "TciServer: tx_sensors_enable" << enabled
                                  << "intervalMs" << intervalMs
                                  << "peer" << session->peer;
                }
            }
        }

        // Phase 17: TX audio mutex — intercept trx:N,true,tci; and trx:N,false;
        //
        // Porting from Thetis TCIServer.cs:3489-3516 [v2.10.3.13]:
        //   bool useTciAudio = args.Length > 2 && args[2].ToLower() == "tci";
        //   bool wantsActiveTciPtt = useTciAudio && bOK && bMox && ...;
        //   if (wantsActiveTciPtt) ownsActiveTciPtt = m_server.TryAcquireActiveTxAudioListener(this);
        //   else m_server.ReleaseActiveTxAudioListener(this);
        //   m_tciPttActive = wantsActiveTciPtt && ownsActiveTciPtt;
        //
        // Longpath simplification: TryAcquire/Release runs directly in the
        // main-thread slot; no per-listener thread lock needed because all
        // WebSocket callbacks run on the same Qt event loop.
        {
            const QString kTrx = QStringLiteral("trx:");
            if (trimmed.startsWith(kTrx)) {
                // Parse "trx:N,bool[,tci]"
                const QString args = trimmed.mid(kTrx.size());
                const QStringList parts = args.split(QLatin1Char(','));
                if (parts.size() >= 2) {
                    // Is the third arg "tci"?
                    const bool hasTciArg = (parts.size() >= 3 &&
                        parts.at(2).trimmed().compare(QLatin1String("tci"),
                            Qt::CaseInsensitive) == 0);

                    const bool wantsMox = (parts.at(1).trimmed().compare(
                        QLatin1String("true"), Qt::CaseInsensitive) == 0);

                    // Who keyed the radio (2026-09-17): remember the socket
                    // behind every trx:N,true — with or without ",tci" —
                    // and forget it on trx:N,false from the same socket.
                    // onClientDisconnected() uses this to unkey a radio whose
                    // keying client has vanished. See the member note in
                    // TciServer.h.
                    // ── Sendesperre für das Netz, Stelle 1 von 3 ─────────────
                    //
                    // Die andere sitzt bei der Annahme von TX-Ton. Beide sind
                    // nötig, siehe dort. Ein Client aus dem Netz, der nicht
                    // senden darf, bekommt sein trx:…,true schlicht nicht
                    // ausgeführt — und der Zustand wird ihm auch nicht
                    // bestätigt, damit seine Anzeige nicht behauptet, es liefe.
                    if (wantsMox && giltAlsNetz(*session) && !remoteTxAllowed()) {
                        qCWarning(lcTci)
                            << "TciServer: Sendewunsch von" << session->peer
                            << "abgelehnt — Senden aus dem Netz ist nicht"
                            << "freigegeben (TciAllowRemoteTx)";
                        sendeAblehnung(session, QStringLiteral("nicht freigegeben"));
                        return;
                    }

                    if (wantsMox) {
                        if (m_moxOwner.data() != ws) { m_ownerPingsUnanswered = 0; }
                        m_moxOwner = ws;
                        startKeyedWatchdog();
                    } else if (!m_moxOwner.isNull() && m_moxOwner.data() == ws) {
                        m_moxOwner = nullptr;
                        stopKeyedWatchdog();
                    }

                    if (hasTciArg && wantsMox) {
                        // Client wants TX audio ownership.
                        // From Thetis TCIServer.cs:7625-7643 [v2.10.3.13] —
                        // TryAcquireActiveTxAudioListener: grant if no current
                        // owner or the owner IS this client; else deny.
                        if (m_txAudioActiveClient.isNull() ||
                            m_txAudioActiveClient.data() == ws) {
                            m_txAudioActiveClient = ws;
                            qCInfo(lcTci) << "TciServer: TX audio mutex acquired by"
                                          << session->peer;
                            // Phase 23: notify indicator / MainWindow.
                            emit txAudioActiveClientChanged(ws);
                            // Phase 3J-1 bench fix (2026-05-10): start
                            // TX_CHRONO timing frames so WSJT-X begins
                            // streaming TX_AUDIO_STREAM binary frames.
                            // Parse rx from "trx:N,..." first arg.
                            const int trxIdx = parts.at(0).trimmed().toInt();
                            startTxChrono(ws, trxIdx);
                        } else {
                            // Phase 26 review finding #10: m_clients.value(key, make_shared<>())
                            // allocates a default TciClientSession just to read its peer field.
                            // Use explicit find + fallback string instead — zero allocation path.
                            auto heldIt = m_clients.find(m_txAudioActiveClient.data());
                            const QString heldBy = (heldIt != m_clients.end())
                                ? heldIt.value()->peer
                                : QStringLiteral("(unknown)");
                            qCInfo(lcTci) << "TciServer: TX audio mutex denied for"
                                          << session->peer
                                          << "(held by" << heldBy << ")";
                        }
                    } else if (!wantsMox) {
                        // trx:N,false — release mutex if this client held it.
                        // From Thetis TCIServer.cs:7646-7652 [v2.10.3.13] —
                        // ReleaseActiveTxAudioListener: clear if owner matches.
                        if (!m_txAudioActiveClient.isNull() &&
                            m_txAudioActiveClient.data() == ws) {
                            m_txAudioActiveClient = nullptr;
                            qCInfo(lcTci) << "TciServer: TX audio mutex released by"
                                          << session->peer;
                            // Phase 23: notify indicator / MainWindow.
                            emit txAudioActiveClientChanged(nullptr);
                            // Phase 3J-1 bench fix: stop TX_CHRONO frames.
                            stopTxChrono();
                        }
                    }
                }
            }
        }
    }

    // From design doc §1 + Sweep B silent-error invariant:
    // handleCommand returns the synchronous response (empty for unknown
    // commands per Sweep B; non-empty for queries that have a reply).
    // Response goes only to the originating client (unicast).
    //
    // Phase 14: push into the per-client TciSendQueue instead of calling
    // sendTextMessage directly. The drain timer pumps frames from the queue
    // in priority order. Coalescing (Thetis m_outboundCoalescedFrames at
    // TCIServer.cs:769-774 [v2.10.3.13]) lands in Phase 15.
    const QString response = m_protocol->handleCommand(msg);
    if (!response.isEmpty()) {
        session->sendQueue.push(TciSendQueue::Priority::Control, response);
    }

    // From design doc §1: notifications drain after each handleCommand and
    // broadcast to ALL clients (including the originator), mirroring Thetis's
    // outbound-frame fan-out at TCIServer.cs:1662-1791 [v2.10.3.13].
    // Phase 14: push into each client's queue instead of direct sendTextMessage.
    while (m_protocol->hasPendingNotification()) {
        const QString notif = m_protocol->takePendingNotification();
        for (auto sit = m_clients.cbegin(); sit != m_clients.cend(); ++sit) {
            // Dasselbe Anmeldetor wie im Abflusstakt. Es gibt ZWEI Stellen,
            // die Meldungen verteilen — diese hier und die im Takt —, und
            // beim ersten Einbau bekam nur die andere das Tor. Eine halb
            // geschlossene Tuer ist keine: wer den Port findet, konnte ueber
            // genau diesen Weg weiter mitlesen, was die Station tut, ohne
            // das Token zu kennen. Gefunden bei der Durchsicht der eigenen
            // Reparatur (2026-09-30).
            if (!sit.value()->authenticated) { continue; }
            sit.value()->sendQueue.push(TciSendQueue::Priority::Control, notif);
        }
    }
}

// ── onBinaryMessageReceived() ────────────────────────────────────────────────
//
// Phase 17: parse inbound TCI binary frames and route TX_AUDIO_STREAM (type 2)
// to the TX audio pipeline.  All other stream types are silently ignored per
// Thetis TCIServer.cs:5614 [v2.10.3.13] ("if streamType != TX_AUDIO_STREAM … return").
//
// Porting from Thetis TCIServer.cs:5602-5703 [v2.10.3.13] — handleBinaryFrame.
//
// TX mutex: only the client registered as m_txAudioActiveClient may push audio.
// Other clients' binary frames are silently dropped and their txFramesDropped
// counter incremented.  This maps to the Thetis TryAcquireActiveTxAudioListener /
// m_tciPttActive per-client gate (TCIServer.cs:7625-7651 [v2.10.3.13]).

void TciServer::onBinaryMessageReceived(const QByteArray& data)
{
    auto* ws = qobject_cast<QWebSocket*>(sender());
    if (!ws) { return; }
    auto it = m_clients.find(ws);
    if (it == m_clients.end()) { return; }
    auto& session = it.value();

    // From Thetis TCIServer.cs:5604-5605 [v2.10.3.13]:
    //   if (payload == null || payload.Length < 64) return;
    if (data.size() < 64) { return; }

    // ── Parse 64-byte LE header ───────────────────────────────────────────────
    //
    // From Thetis TCIServer.cs:5607-5612 [v2.10.3.13]:
    //   int receiver   = BitConverter.ToInt32(payload, 0);
    //   int sampleRate = BitConverter.ToInt32(payload, 4);
    //   TCISampleType sampleType = (TCISampleType)BitConverter.ToUInt32(payload, 8);
    //   int length     = BitConverter.ToInt32(payload, 20);
    //   TCIStreamType streamType = (TCIStreamType)BitConverter.ToUInt32(payload, 24);
    //   int headerChannels = BitConverter.ToInt32(payload, 28);
    auto readI32 = [&](int off) -> qint32 {
        const auto* p = reinterpret_cast<const uchar*>(data.constData() + off);
        return static_cast<qint32>(
            static_cast<quint32>(p[0]) |
            (static_cast<quint32>(p[1]) << 8) |
            (static_cast<quint32>(p[2]) << 16) |
            (static_cast<quint32>(p[3]) << 24));
    };

    // const int receiver     = readI32(0);   // future: multi-RX routing
    const int sampleRate    = readI32(4);
    const int sampleTypeInt = readI32(8);
    const int length        = readI32(20);  // flat count of encoded values
    const int streamTypeInt = readI32(24);
    const int headerChannels = readI32(28);

    // From Thetis TCIServer.cs:5614-5615 [v2.10.3.13]:
    //   if (streamType != TCIStreamType.TX_AUDIO_STREAM || length <= 0) return;
    if (streamTypeInt != static_cast<int>(TciStreamType::TxAudioStream)) { return; }
    if (length <= 0) { return; }

    // ── Sendesperre für das Netz, Stelle 2 von 3 (2026-09-30) ────────────────
    //
    // Die andere sitzt im trx-Weg. BEIDE sind nötig: sperrte man nur das
    // Tasten, könnte ein Client weiter TX-Ton einspeisen und über eine andere
    // Quelle (VOX, lokales MOX) senden; sperrte man nur den Ton, könnte er
    // tasten und einen Träger stehen lassen. Ein halb gesperrter Sendeweg ist
    // kein gesperrter Sendeweg.
    //
    // Auf Loopback greift das nicht — WSJT-X und JTDX schicken hier ihren
    // Sendeton, und daran ändert sich nichts.
    if (!session->authenticated) { return; }
    if (giltAlsNetz(*session) && !remoteTxAllowed()) { return; }

    // ── TX mutex gate ─────────────────────────────────────────────────────────
    //
    // Only the active TX client may push audio. All others silently dropped.
    // Mirrors Thetis per-client m_tciPttActive gate (TCIServer.cs:5547 [v2.10.3.13]).
    if (m_txAudioActiveClient.isNull() || m_txAudioActiveClient.data() != ws) {
        session->txFramesDropped++;
        return;
    }

    // ── bytesPerSample + payload bounds check ─────────────────────────────────
    //
    // From Thetis TCIServer.cs:5617-5621 [v2.10.3.13]:
    //   int bytesPerSample = getBytesPerSample(sampleType);
    //   int dataOffset = 64;
    //   int actualDataBytes = payload.Length - dataOffset;
    //   if (actualDataBytes < bytesPerSample) return;
    const int bps = TciBinaryFrame::bytesPerSample(sampleTypeInt);
    const int dataOffset = 64;
    const int actualDataBytes = data.size() - dataOffset;
    if (actualDataBytes < bps) { return; }

    const int actualValueCount = actualDataBytes / bps;

    // ── Modern vs legacy header detection ─────────────────────────────────────
    //
    // From Thetis TCIServer.cs:5628-5652 [v2.10.3.13]:
    //   bool modernHeader = (headerChannels == 1 || headerChannels == 2);
    //   if (modernHeader) {
    //       channels = headerChannels;
    //       decodedValueCount = Math.Min(length, actualValueCount);
    //       if (channels > 1) decodedValueCount -= decodedValueCount % channels;
    //   } else {
    //       // legacy/JTDX: no real channels field
    //       if (actualValueCount >= length * 2) channels = 2; else channels = 1;
    //       decodedValueCount = Math.Min(length, actualValueCount);
    //       if (channels > 1) decodedValueCount -= decodedValueCount % channels;
    //   }
    const bool modernHeader = (headerChannels == 1 || headerChannels == 2);

    int channels;
    int decodedValueCount;

    if (modernHeader) {
        channels = headerChannels;
        decodedValueCount = std::min(length, actualValueCount);
        if (channels > 1) {
            decodedValueCount -= decodedValueCount % channels;
        }
    } else {
        // legacy/JTDX
        channels = (actualValueCount >= length * 2) ? 2 : 1;
        decodedValueCount = std::min(length, actualValueCount);
        if (channels > 1) {
            decodedValueCount -= decodedValueCount % channels;
        }
    }

    if (decodedValueCount <= 0) { return; }

    // ── Decode samples ────────────────────────────────────────────────────────
    //
    // From Thetis TCIServer.cs:5657 [v2.10.3.13]:
    //   float[] decoded = decodeSamples(payload, dataOffset, decodedValueCount, sampleType);
    std::vector<float> decoded = TciBinaryFrame::decodeSamples(
        data, dataOffset, decodedValueCount, sampleTypeInt);

    // ── NaN/Inf zero + clamp [-4.0, 4.0] ─────────────────────────────────────
    //
    // From Thetis TCIServer.cs:5658-5673 [v2.10.3.13]:
    //   for (int i = 0; i < decoded.Length; i++) {
    //       float sample = decoded[i];
    //       if (float.IsNaN(sample) || float.IsInfinity(sample)) decoded[i] = 0.0f;
    //       else if (sample > 4.0f)  decoded[i] = 4.0f;
    //       else if (sample < -4.0f) decoded[i] = -4.0f;
    //   }
    // Note: clamp range is [-4.0, 4.0] — Thetis permits TX-side overdrive.
    for (float& s : decoded) {
        if (std::isnan(s) || std::isinf(s)) {
            s = 0.0f;
        } else if (s > 4.0f) {
            s = 4.0f;
        } else if (s < -4.0f) {
            s = -4.0f;
        }
    }

    // ── Push to TX audio ring ─────────────────────────────────────────────────
    //
    // Thetis enqueues a TCIQueuedTxAudio (with bounded drop-oldest) at
    // TCIServer.cs:5687-5702 [v2.10.3.13].  Longpath pushes raw decoded
    // float bytes into a server-wide SPSC ring.  Drop behaviour: tryPushCopy
    // drops the newest bytes on overflow (partial write) — the ring's natural
    // behaviour matches Thetis's oldest-drop semantics for practical purposes
    // (both prevent unbounded growth; TCI latency is <20ms so overflow is rare).
    //
    // `decodedValueCount` is the flat interleaved count (L,R,L,R... for stereo
    // or L,L,L... for mono).  The ring stores raw float bytes; TxChannel's
    // feedTxAudioFromTci drains them per block.
    const int frames = (channels > 1) ? (decodedValueCount / channels) : decodedValueCount;
    if (frames > 0) {
        m_txAudioRing.tryPushCopy(
            reinterpret_cast<const uint8_t*>(decoded.data()),
            static_cast<qint64>(decodedValueCount) * static_cast<qint64>(sizeof(float)));
    }

    // ── Dispatch to TxChannel via cross-thread queued invoke ─────────────────
    //
    // Phase 3J-1 review P1.1: TxChannel lives on TxWorkerThread; calling
    // feedTxAudioFromTci directly from this (main-thread) handler would race
    // the worker pump.  We use QMetaObject::invokeMethod with
    // Qt::QueuedConnection so the slot fires on TxChannel's owning thread.
    //
    // The decoded samples are packed into a QByteArray (value type) before the
    // invoke so the argument is safely deep-copied into the queued event — a
    // raw float* would be dangling by the time the event is processed.
    //
    // When m_model is null (unit tests with no TxChannel) we skip the invoke
    // and leave the bytes in m_txAudioRing so peekTxRingSize() assertions work.
    if (m_model && frames > 0) {
        WdspEngine* wdsp = m_model->wdspEngine();
        if (wdsp && wdsp->isInitialized()) {
            // TX channel uses WdspEngine::kTxChannelId (== WDSP.id(kind=1=TX,
            // instance=0)) per Thetis dsp.cs:926-944 [v2.10.3.15].  Created by
            // RadioModel::connectToRadio with that same constant.  Calling
            // txChannel(0) returns nullptr because ID 0 is an RX slice channel
            // (the map is keyed by raw WDSP channel ID, not by TX-instance
            // index).
            TxChannel* txCh = wdsp->txChannel(WdspEngine::kTxChannelId);
            if (txCh) {
                const QByteArray payloadCopy(
                    reinterpret_cast<const char*>(decoded.data()),
                    static_cast<qsizetype>(decoded.size()) * static_cast<qsizetype>(sizeof(float)));

                QMetaObject::invokeMethod(txCh, "feedTxAudioFromTci",
                                          Qt::QueuedConnection,
                                          Q_ARG(QByteArray, payloadCopy),
                                          Q_ARG(int, frames),
                                          Q_ARG(int, channels),
                                          Q_ARG(int, sampleRate));

                // Drop the bytes we staged in the ring — the queued invoke will
                // drain via driveOneTxBlock on the worker thread.
                m_txAudioRing.dropOldest(
                    static_cast<size_t>(decodedValueCount) * sizeof(float));
            }
        }
    }
    // Note: m_txAudioRing holds the data for test-only peekTxRingSize() calls
    // when m_model is null (unit test scenario without a real TxChannel).
}

// ── setPingIntervalMs() ──────────────────────────────────────────────────────
//
// From Thetis TCIServer.cs:2650 [v2.10.3.13] — Thetis hardcodes 20000ms
// (1000 * 20); we expose a setter for testability.
// If the ping timer is already running, apply the new interval immediately
// so that test-driven calls to setPingIntervalMs(200) take effect without
// requiring a stop/start cycle.

void TciServer::setPingIntervalMs(int ms)
{
    m_pingIntervalMs = ms;
    if (m_pingTimer->isActive()) {
        m_pingTimer->setInterval(ms);
    }
}

// ── injectAudioFrameForTest() ─────────────────────────────────────────────────
//
// Phase 16 Task 16.4: test-only hook.  Delegates to the private
// onAudioFrameReady slot so integration tests can feed synthetic audio into
// the per-slice ring buffer without needing a real RxChannel / WdspEngine.
//
// This wrapper exists because onAudioFrameReady is private (signal-connected
// internally via Qt::DirectConnection).  Production code never calls this
// method; the only caller is tst_tci_audio_roundtrip.

void TciServer::injectAudioFrameForTest(int slice, const float* L, const float* R,
                                         int n, int srcRate)
{
    onAudioFrameReady(slice, L, R, n, srcRate);
}

// ── TX_CHRONO frame senders ──────────────────────────────────────────────────
//
// Phase 3J-1 bench fix (2026-05-10): WSJT-X (and JTDX, FlDigi-TCI, etc.) only
// stream TX_AUDIO_STREAM binary frames in response to TX_CHRONO timing frames
// that the server sends.  Without these, the client engages PTT, the server
// acquires the mutex, the radio keys, but the client never streams any audio
// — exactly the bench symptom we hit and that the user diagnosed.
//
// Ported from AetherSDR src/core/TciServer.cpp (verified working with
// WSJT-X 2.7.x).  AetherSDR comment: "WSJT-X only sends TX audio in response
// to TX_CHRONO (type=3) frames."  Also matches Thetis TCIServer.cs:5530-5533
// [v2.10.3.13] which calls
//   sendBinaryFrame(buildStreamPayload(receiver, sampleRate, sampleType,
//                                       requestLength, TCIStreamType.TX_CHRONO,
//                                       channels, Array.Empty<byte>()));
// (header-only frame; payload is empty).

void TciServer::startTxChrono(QWebSocket* client, int trx)
{
    if (!client || !m_txChronoTimer) {
        return;
    }
    m_txChronoClient = client;
    m_txChronoTrx    = trx;
    m_txChronoClock.start();
    m_txChronoAccumNs = 0;
    m_txChronoTimer->start();
    // Send an immediate frame so the client can begin streaming audio
    // without waiting for the first 21 ms period to elapse.  AetherSDR
    // does the same (src/core/TciServer.cpp:1117).
    sendTxChronoFrame(client);
    qCInfo(lcTci) << "TciServer: TX_CHRONO started for trx" << trx
                  << "client" << static_cast<const void*>(client);
}

// ── Phase 3J-1 closeout Items 11+13 (2026-05-12): TX gain + peak forwarders.
//
// TxChannel may not exist yet at call time (WDSP not initialized, or no
// hardware connection).  The setter no-ops in that case; the getter
// returns 0 so the TciApplet meter sits at the floor.

void TciServer::setTciTxGainLinear(float lin)
{
    if (!m_model) { return; }
    if (auto* wdsp = m_model->wdspEngine()) {
        if (auto* tx = wdsp->txChannel(WdspEngine::kTxChannelId)) {
            tx->setTciTxGainLinear(lin);
        }
    }
}

float TciServer::tciTxPeakAbs() const
{
    if (!m_model) { return 0.0f; }
    if (auto* wdsp = m_model->wdspEngine()) {
        if (auto* tx = wdsp->txChannel(WdspEngine::kTxChannelId)) {
            return tx->tciTxPeakAbs();
        }
    }
    return 0.0f;
}

void TciServer::stopTxChrono()
{
    if (m_txChronoTimer && m_txChronoTimer->isActive()) {
        m_txChronoTimer->stop();
    }
    m_txChronoClient = nullptr;
    m_txChronoClock.invalidate();
    m_txChronoAccumNs = 0;

    // Phase 3J-1 bench fix (2026-05-10): drain the TCI input ring on
    // cycle stop so the next TX cycle starts with a clean buffer.
    // Without this, leftover audio from the just-ended cycle sits in the
    // ring; the next cycle's worker pull plays that stale tail FIRST,
    // throwing off FT8's strict 15 s timing cadence.  Worker has already
    // stopped pulling (m_tciAudioActive flipped false on mutex release),
    // so this is safe to call from the main thread.
    if (m_model) {
        if (auto* wdsp = m_model->wdspEngine()) {
            if (auto* txCh = wdsp->txChannel(WdspEngine::kTxChannelId)) {
                txCh->clearTciAudio();
            }
        }
    }

    qCInfo(lcTci) << "TciServer: TX_CHRONO stopped";
}

void TciServer::sendTxChronoFrame(QWebSocket* client)
{
    if (!client) { return; }
    // From Thetis TCIServer.cs:5530-5533 [v2.10.3.13] —
    // sendBinaryFrame(buildStreamPayload(receiver, sampleRate, sampleType,
    //   requestLength, TCIStreamType.TX_CHRONO, channels, Array.Empty<byte>())).
    //
    // length = 2048 matches AetherSDR (verified working with WSJT-X) and
    // corresponds to 1024 stereo float pairs == 21.33 ms at 48 kHz.  Both
    // operands are passed verbatim — buildStreamPayload with samples=nullptr
    // produces the 64-byte header-only frame Thetis sends as TX_CHRONO.
    const QByteArray frame = TciBinaryFrame::buildStreamPayload(
        /*receiver=*/m_txChronoTrx,
        /*sampleRate=*/48000,
        /*sampleType=*/3,           // Float32
        /*length=*/2048,
        /*streamType=*/3,           // TX_CHRONO
        /*channels=*/2,
        /*samples=*/nullptr);       // header-only — no payload
    client->sendBinaryMessage(frame);
}

// ── onRawIqDataReceived() ─────────────────────────────────────────────────────
//
// Phase 18 Task 18.1: IQ binary stream tap.
// Connected to RadioModel::rawIqData with Qt::QueuedConnection so this slot
// always fires on the main thread (where m_clients and QWebSocket live).
//
// Porting from Thetis TCIServer.cs:5397-5435 [v2.10.3.13] —
//   wantsIQStream(receiver): AlwaysStreamIQ override OR per-client
//   m_iqStreamEnabled.Contains(receiver).
//   PublishIQSamples: encode + sendBinaryFrame per subscribed client.
//
// IQSwap: from Thetis TCIServer.cs:6111 [v2.10.3.13].  When TciIqSwap is
// True (default), each (I, Q) pair is swapped to (Q, I) before encoding.
// Default True per design doc §10.
//
// Header `length` field: for IQ frames, length = complexSamples * 2 (total
// floats), NOT per-channel.  Bug-for-bug parity with Thetis which passes
// complexSamples * 2 at cs:5434 [v2.10.3.13].
//
// RadioModel emits rawIqData only for RX1 (slice 0) in the current
// single-receiver architecture; Phase 3F multi-pan will add per-receiver
// variants.  This slot therefore treats all incoming data as receiver=0.

void TciServer::onRawIqDataReceived(const QVector<float>& interleavedIQ)
{
    if (m_clients.isEmpty()) { return; }
    if (interleavedIQ.isEmpty()) { return; }

    // Phase 18: RadioModel::rawIqData fires only for RX1 (slice 0).
    // Phase 3F will add per-receiver variants.
    constexpr int kReceiver = 0;  // From design doc Phase 18 §Note

    // Read per-call so AppSettings changes take effect immediately.
    auto& settings = AppSettings::instance();

    // IQSwap flag — From Thetis TCIServer.cs:6111 [v2.10.3.13].
    // Default True per design doc §10.
    const bool iqSwap = settings.value(QStringLiteral("TciIqSwap"),
                                        QStringLiteral("True")).toString()
                         == QStringLiteral("True");

    // AlwaysStreamIQ override — From Thetis TCIServer.cs:5401 [v2.10.3.13]:
    //   if (m_server != null && m_server.AlwaysStreamIQ) return true;
    const bool alwaysStream = settings.value(QStringLiteral("TciAlwaysStreamIq"),
                                              QStringLiteral("False")).toString()
                              == QStringLiteral("True");

    // Apply IQSwap in-place on a copy so the original QVector stays unchanged.
    // From Thetis TCIServer.cs:6111 [v2.10.3.13] — swap I/Q sample order.
    QVector<float> outBuf = interleavedIQ;
    if (iqSwap) {
        const int pairs = outBuf.size() / 2;
        for (int i = 0; i < pairs; ++i) {
            std::swap(outBuf[i * 2], outBuf[i * 2 + 1]);
        }
    }

    // complexSamples is the number of (I, Q) pairs.
    // length field for IQ frames = complexSamples * 2 (total floats).
    // From Thetis TCIServer.cs:5434 [v2.10.3.13]:
    //   sendBinaryFrame(buildStreamPayload(receiver, sampleRate,
    //       TCISampleType.FLOAT32, complexSamples * 2, TCIStreamType.IQ_STREAM,
    //       2, encoded));
    // NOTE: audio uses perChSamples * channels (same math but different semantic
    // labelling); IQ uses complexSamples * 2.  Bug-for-bug parity with Thetis.
    const int complexSamples = outBuf.size() / 2;
    const int lengthField    = complexSamples * 2;  // total floats in the IQ frame

    // IQ sample rate: read the same live value the text-channel iq_samplerate:
    // query/set commands already report (RadioModel::iqSampleRate() — prefers
    // connectionSampleRateHz(), falls back to the cached default only pre-
    // connect; see RadioModel.cpp's "Review P1 #1 fix" comment). The binary
    // frame header previously hardcoded 192000 regardless of the radio's
    // actual configured rate, so a client trusting this header (rather than
    // separately polling iq_samplerate:) would silently decode a 384 kHz or
    // 48 kHz stream as if it were 192 kHz. 192000 remains the fallback only
    // for the m_model-null edge case, matching the class's existing default.
    // Phase 3F multi-pan will still need to pass the actual per-receiver rate
    // once more than RX1 streams.
    const int iqSampleRate = m_model ? m_model->iqSampleRate() : 192000;

    // Code review, 2026-09-13: same m_clients-iterator/dangling-session
    // hazard as the drain timer's loops above (ws->sendBinaryMessage()
    // can synchronously trigger onClientDisconnected() -> m_clients.erase()
    // mid-loop) -- snapshot for the same reason.
    const QHash<QWebSocket*, std::shared_ptr<TciClientSession>> clientsSnapshot = m_clients;
    for (auto it = clientsSnapshot.cbegin(); it != clientsSnapshot.cend(); ++it) {
        QWebSocket* ws     = it.key();
        const auto& session = it.value();

        // wantsIQStream(kReceiver) — From Thetis TCIServer.cs:5397-5404 [v2.10.3.13]:
        //   if (AlwaysStreamIQ) return true;
        //   return m_iqStreamEnabled.Contains(receiver);
        const bool wants = alwaysStream || session->iqStreamEnabled.contains(kReceiver);
        if (!wants) { continue; }

        // Encode and send.  Always FLOAT32, always 2 channels for IQ.
        // From Thetis TCIServer.cs:5430-5434 [v2.10.3.13] — encodeSamples +
        // buildStreamPayload(receiver, sampleRate, FLOAT32, complexSamples*2,
        //                    IQ_STREAM, 2, encoded).
        const QByteArray frame = TciBinaryFrame::buildStreamPayload(
            kReceiver,
            iqSampleRate,
            static_cast<int>(TciSampleType::Float32),
            lengthField,
            static_cast<int>(TciStreamType::IqStream),
            2,             // always 2 channels for IQ (I + Q)
            outBuf.constData());

        // Begruendung an rueckstauFrei(): roher I/Q ist der teuerste Strom,
        // und was der Client verpasst hat, will er nicht nachgereicht
        // bekommen — er will das Jetzt sehen.
        if (!rueckstauFrei(ws)) { continue; }
        ws->sendBinaryMessage(frame);
    }
}

// ── onFftBinsReady (Longpath-eigen, 2026-09-30) ──────────────────────────────
//
// Das Gegenstück zum I/Q-Abgriff darüber, für Clients, die ein BILD wollen
// statt Rohdaten. Begründung an TciStreamType::SpectrumStream; die Zahl, um
// die es geht: gemessen 404 kB/s für rohes I/Q bei 48 kHz gegen rund 27 kB/s
// für ein fertiges Spektrum.
//
// Zwei Dinge passieren hier, und beide sparen mehr als jede Kompression:
//   1. Verdichten auf die Bildpunktzahl, die der CLIENT genannt hat. Aus
//      bis zu 16384 Bins werden 256 — nur er weiß, wie breit sein Schirm ist.
//   2. Drosseln auf die Bildrate, die der Client genannt hat. Die FFTEngine
//      liefert rund 30 Bilder je Sekunde; ein Telefon will zehn.
//
// Verdichtet wird über den SPITZENWERT, nicht den Mittelwert — wie
// SpectrumWidget::dbmOverRange es am Pult macht. Ein Mittelwert über 64 Bins
// lässt einen schmalen Träger im Rauschen verschwinden, und genau der ist
// das, was man sucht.
//
// Quelle ist RadioModel::spektrumBereit (2026-11-03), nicht mehr die FFTEngine
// von Strom 0 — Begründung in start() und an RadioModel::meldeSpektrum.
void TciServer::onSpektrumBereit(int receiverId, const QVector<float>& binsDbm,
                                 int spanneHz, double mitteHz)
{
    if (binsDbm.isEmpty() || receiverId < 0 || receiverId > 1) { return; }
    if (m_clients.isEmpty()) { return; }

    // Monotone Uhr, nicht die Wanduhr. Die Wanduhr springt: Zeitumstellung,
    // ein NTP-Abgleich, ein Anwender, der die Uhr stellt. Springt sie
    // rueckwaerts, ist `jetzt - lastSpectrumMs` negativ und kleiner als jeder
    // Abstand — das Bild stuende fuer die Dauer des Sprungs still, ohne dass
    // irgendetwas kaputt waere (Durchsicht 2026-09-30). QElapsedTimer laeuft
    // seit Programmstart monoton weiter.
    static QElapsedTimer uhr;
    if (!uhr.isValid()) { uhr.start(); }
    const qint64 jetzt = uhr.elapsed();

    // Gleiche Vorsichtsmaßnahme wie beim I/Q-Abgriff: sendBinaryMessage kann
    // synchron onClientDisconnected auslösen und damit m_clients ändern,
    // während wir darüber laufen.
    const QHash<QWebSocket*, std::shared_ptr<TciClientSession>> schnappschuss = m_clients;
    const int n = binsDbm.size();

    for (auto it = schnappschuss.cbegin(); it != schnappschuss.cend(); ++it) {
        QWebSocket* ws      = it.key();
        const auto& session = it.value();
        if (!session->spectrumEnabled.contains(receiverId)) { continue; }

        const qint64 abstandMs = 1000 / std::max(1, session->spectrumFps);
        if (jetzt - session->lastSpectrumMs < abstandMs) { continue; }
        session->lastSpectrumMs = jetzt;

        const int punkte = std::clamp(session->spectrumPoints, 64, 1024);

        // ── Ausschnitt (2026-10-01) ─────────────────────────────────────────
        //
        // Der Client darf eine Bandbreite verlangen; dann wird mittig
        // beschnitten, BEVOR verdichtet wird. Das ist der Unterschied
        // zwischen "feiner" und "groesser gemalt": die Punkte decken dann
        // weniger Hertz ab, statt dieselben Hertz breiter zu zeigen.
        //
        // Die Bins decken `spanneHz` ab — die Quelle sagt es mit (Abtastrate
        // der FFTEngine, Panadapter-Ausschnitt der Flex). Sagt sie nichts,
        // gilt die zuletzt vom Geraet gemeldete I/Q-Abtastrate
        // (m_fftSampleRate). Ist auch die unbekannt, bleibt es bei allem —
        // lieber die ganze Breite als ein falsch beschnittener Ausschnitt.
        int erstesBin = 0;
        int letztesBin = n;   // ausschliesslich
        const int abtastrate = (spanneHz > 0)
            ? spanneHz : m_fftSampleRate.load(std::memory_order_acquire);
        if (session->spectrumSpanHz > 0 && abtastrate > 0
            && session->spectrumSpanHz < abtastrate) {
            const double anteil = double(session->spectrumSpanHz) / double(abtastrate);
            const int breite = std::max(punkte, int(std::lround(n * anteil)));
            if (breite < n) {
                erstesBin  = (n - breite) / 2;
                letztesBin = erstesBin + breite;
            }
        }
        const int sichtbar = letztesBin - erstesBin;

        // ── Die WIRKLICHE Spanne melden, sobald sie sich aendert ────────────
        //
        // Begruendung an TciClientSession::spectrumSpanGemeldetHz. Kurz: der
        // Client rechnet Abstimmstrich, Durchlassband und das Schieben des
        // Wasserfalls aus SEINEM Wunsch. Der Zuschnitt oben kann davon
        // abweichen — die Untergrenze `punkte` hebt eine zu schmale Bitte an,
        // und ohne bekannte Abtastrate wird gar nicht beschnitten. Dann sitzt
        // beim Bediener alles falsch, ohne dass irgendwo etwas davon steht.
        //
        // 0 heisst "volle Breite, Spanne unbekannt" — der Client faellt dann
        // auf die I/Q-Rate zurueck, die er ohnehin kennt.
        const int spanneEffektivHz =
            (abtastrate > 0 && n > 0)
                ? static_cast<int>(std::lround(double(sichtbar) / double(n)
                                               * double(abtastrate)))
                : 0;
        if (spanneEffektivHz != session->spectrumSpanGemeldetHz) {
            session->spectrumSpanGemeldetHz = spanneEffektivHz;
            // Control-Rang, nicht Urgent: das ist eine Auskunft, kein
            // Sendebefehl. Und nur bei AENDERUNG — sonst haengt an jedem
            // Bild eine Textzeile, zehnmal je Sekunde.
            session->sendQueue.push(TciSendQueue::Priority::Control,
                QStringLiteral("spectrum_span:%1,%2;")
                    .arg(receiverId).arg(spanneEffektivHz));
        }

        // ── Die Bildmitte melden, sobald sie sich aendert (2026-11-03) ──────
        //
        // Begruendung an TciClientSession::spectrumMitteGemeldetHz. Die Quelle
        // sagt sie mit (Flex: Panadapter-Ausschnitt); sagt sie nichts, gilt
        // der Strom-Mittelpunkt des Zuteilers. Bleibt beides aus, wird nichts
        // gemeldet — lieber keine Skala als eine falsche.
        const double mitte = (mitteHz > 0.0)
            ? mitteHz
            : (m_model.isNull() ? 0.0 : m_model->streamCentreHz(receiverId));
        const qint64 mitteGerundet = (mitte > 0.0) ? qint64(std::llround(mitte)) : 0;
        if (mitteGerundet > 0 && mitteGerundet != session->spectrumMitteGemeldetHz) {
            session->spectrumMitteGemeldetHz = mitteGerundet;
            session->sendQueue.push(TciSendQueue::Priority::Control,
                QStringLiteral("spectrum_centre:%1,%2;")
                    .arg(receiverId).arg(mitteGerundet));
        }

        QVector<float> bild(punkte);
        for (int i = 0; i < punkte; ++i) {
            // Bereichsgrenzen in 64 Bit rechnen: 16384 Bins mal 1024 Punkte
            // läuft in int noch nicht über, aber die Rechnung soll auch dann
            // stimmen, wenn die FFT einmal größer wird.
            const int von = erstesBin
                + static_cast<int>(static_cast<qint64>(i) * sichtbar / punkte);
            const int bis = std::max(von + 1, erstesBin
                + static_cast<int>(static_cast<qint64>(i + 1) * sichtbar / punkte));
            float spitze = -200.0f;
            for (int b = von; b < bis && b < letztesBin && b < n; ++b) {
                if (binsDbm[b] > spitze) { spitze = binsDbm[b]; }
            }
            bild[i] = spitze;
        }

        // Ein Bild, das zwanzig Sekunden alt ist, hilft niemandem mehr.
        if (!rueckstauFrei(ws)) { continue; }
        ws->sendBinaryMessage(TciBinaryFrame::buildSpectrumPayload(
            receiverId, session->spectrumFps, punkte, bild.constData()));
        // Ankunft melden, nicht Absicht: "abonniert" stand am 2026-11-02 im
        // Protokoll, waehrend 0 Rahmen gingen. Einmal je Sitzung.
        if (!session->spectrumErstesBildGemeldet) {
            session->spectrumErstesBildGemeldet = true;
            qCInfo(lcTci) << "TciServer: erstes Spektrumbild gesendet, rx"
                          << receiverId << n << "Bins ->" << punkte
                          << "Punkte, Spanne" << spanneEffektivHz
                          << "Hz, Mitte" << mitteGerundet
                          << "Hz, peer" << session->peer;
        }
    }
}

// ── injectRawIqForTest() ──────────────────────────────────────────────────────
//
// Phase 18 Task 18.1: test-only hook.  Delegates directly to
// onRawIqDataReceived so integration tests can feed synthetic IQ into the
// pipeline without needing a real RadioModel / FFTEngine.
//
// This wrapper exists because onRawIqDataReceived is a private slot
// (Qt-connected internally).  Production code never calls this method;
// the only caller is tst_tci_iq_roundtrip.

void TciServer::injectRawIqForTest(const QVector<float>& interleavedIQ)
{
    onRawIqDataReceived(interleavedIQ);
}

// ── activeIqSubscriberCount() ─────────────────────────────────────────────────
//
// Phase 18 Task 18.1: count of sessions currently subscribed to IQ stream
// for the given receiver index.  Counts per-client iqStreamEnabled hits;
// does NOT add 1 for AlwaysStreamIQ (that flag applies globally, not per
// session count).  Exposed for tst_tci_iq_roundtrip assertions.

int TciServer::activeIqSubscriberCount(int receiver) const
{
    int count = 0;
    for (auto it = m_clients.cbegin(); it != m_clients.cend(); ++it) {
        if (it.value()->iqStreamEnabled.contains(receiver)) {
            ++count;
        }
    }
    return count;
}

QWebSocket* TciServer::moxOwnerForTest() const
{
    return m_moxOwner.data();
}

void TciServer::setRxMesswert(int art, double dbm)
{
    if (art < 0 || art > 3 || !std::isfinite(dbm)) { return; }
    m_rxMess[art] = dbm;
    m_rxMessMs[art] = QDateTime::currentMSecsSinceEpoch();
}

QStringList TciServer::rxZusatzRahmen(double avgDbm) const
{
    const qint64 jetzt = QDateTime::currentMSecsSinceEpoch();
    const auto frisch = [&](int art) {
        return m_rxMessMs[art] > 0 && jetzt - m_rxMessMs[art] < (art == 3 ? 3000 : 1000);
    };
    const double peak   = frisch(0) ? m_rxMess[0] : avgDbm;
    const double maxBin = frisch(1) ? m_rxMess[1] : avgDbm;
    QStringList r;
    // From Thetis TCIServer.cs:909-911 [v2.10.3.15] -- SetRxChannelReading(
    // receiver, 0, signal, avg_signal, peak_bin_signal).
    r << TciSensorManager::formatRxChannelSensorsEx(0, 0, peak, avgDbm, maxBin);
    if (frisch(2)) {
        r << QStringLiteral("rx_rauschflur:0,%1;").arg(QString::number(m_rxMess[2], 'f', 1));
    }
    if (frisch(3)) {
        r << QStringLiteral("rx_rade_snr:0,%1;").arg(QString::number(m_rxMess[3], 'f', 1));
    }
    return r;
}

#endif // HAVE_WEBSOCKETS

void TciServer::meldeBaken(const QString& zeile)
{
    if (zeile == m_bakenStand) { return; }
    m_bakenStand = zeile;
    if (m_protocol) { m_protocol->enqueueLocalBroadcast(zeile); }
}

// baken_plan:<call>:<ort>:<locator>|... in Sendereihenfolge; Baender 20..10 m.
QString TciServer::bakenPlanZeile()
{
    const auto pct = [](const QString& s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); };
    QStringList b;
    for (const Bakenplan::Bake& k : Bakenplan::baken()) {
        b << QStringLiteral("%1:%2:%3").arg(pct(QString::fromLatin1(k.call)),
                 pct(QString::fromUtf8(k.ort)), pct(QString::fromLatin1(k.locator)));
    }
    QStringList baender;
    for (int i = 0; i < Bakenplan::kBaender; ++i) { baender << Bakenplan::bandName(i); }
    return QStringLiteral("baken_plan:%1,%2;").arg(baender.join(QLatin1Char('|')), b.join(QLatin1Char('|')));
}

// baken_ist:<laeuft>,<bandwahl>,<gezeigt>,<bake jetzt>,<meldung>,<empfaenger>,<zellen>;
// Zelle: <bake>.<band>:<g|n>:<striche>:<snr>:<alter s>, nur gemessene.
QString TciServer::bakenIstZeile(const Bakenmonitor& m, int gezeigtesBand, const QString& meldung,
                                 const QString& empfaenger, qint64 jetztMs)
{
    const auto pct = [](const QString& s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); };
    QStringList z;
    for (int band = 0; band < Bakenplan::kBaender; ++band) {
        for (int bake = 0; bake < Bakenplan::kBaken; ++bake) {
            const Bakenmonitor::Messung* x = m.letzte(bake, band);
            if (!x || x->ergebnis.befund == Bakenmessung::Befund::OhneDaten) { continue; }
            const bool gehoert = x->ergebnis.befund == Bakenmessung::Befund::Gehoert;
            z << QStringLiteral("%1.%2:%3:%4:%5:%6").arg(bake).arg(band).arg(gehoert ? QStringLiteral("g") : QStringLiteral("n"))
                     .arg(gehoert ? x->ergebnis.striche : 0)
                     .arg(gehoert ? QString::number(x->ergebnis.snrDb, 'f', 0) : QString())
                     .arg(std::max<qint64>(0, (jetztMs - x->slotBeginnMs) / 1000));
        }
    }
    return QStringLiteral("baken_ist:%1,%2,%3,%4,%5,%6,%7;").arg(m.laeuft() ? 1 : 0).arg(m.bandWahl())
        .arg(gezeigtesBand).arg(m.bakeJetzt()).arg(pct(meldung), pct(empfaenger), z.join(QLatin1Char('|')));
}

// rx_eq_ist:<an>,<vorverst>,<b0|..|b9>,<f0|..|f9>;  leer ohne Scheibe.
QString TciServer::rxEqIstZeile() const
{
    SliceModel* sl = m_model ? m_model->activeSlice() : nullptr;
    if (!sl) { return QStringLiteral("rx_eq_ist:;"); }
    QStringList b, f;
    for (int i = 0; i < SliceModel::kRxEqNumBands; ++i) {
        b << QString::number(sl->rxEqBandDb(i));
        f << QString::number(sl->rxEqFreqHz(i));
    }
    return QStringLiteral("rx_eq_ist:%1,%2,%3,%4;").arg(sl->rxEqEnabled() ? 1 : 0)
        .arg(sl->rxEqPreampDb()).arg(b.join(QLatin1Char('|')), f.join(QLatin1Char('|')));
}

// tx_eq_ist:<an>,<vorverst>,<b0|..|b9>,<f0|..|f9>;  wie rx_eq_ist, TransmitModel.
QString TciServer::txEqIstZeile() const
{
    if (!m_model) { return QStringLiteral("tx_eq_ist:;"); }
    const TransmitModel& tm = m_model->transmitModel();
    QStringList b, f;
    for (int i = 0; i < tm.txEqNumBands(); ++i) {
        b << QString::number(tm.txEqBand(i));
        f << QString::number(tm.txEqFreq(i));
    }
    return QStringLiteral("tx_eq_ist:%1,%2,%3,%4;").arg(tm.txEqEnabled() ? 1 : 0)
        .arg(tm.txEqPreamp()).arg(b.join(QLatin1Char('|')), f.join(QLatin1Char('|')));
}

// bs_ist:<band>,<stelle>,<immer>,<id>:<hz>:<mode>:<lo>:<hi>:<gesperrt>:<name>|...;
// IDs und Namen prozentkodiert. Leer, solange kein Stapel bereit ist.
QString TciServer::bandstapelIstZeile() const
{
    BandStackController* stapel = m_model ? m_model->bandStack() : nullptr;
    SliceModel* aktiv = m_model ? m_model->activeSlice() : nullptr;
    if (!stapel || !stapel->isReady() || !aktiv) { return QStringLiteral("bs_ist:,,,;"); }
    const int sid = aktiv->sliceIndex();
    const Band band = stapel->stackBandFor(sid);
    const auto pct = [](const QString& s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); };
    QStringList k;
    for (const BandStackEntry& e : stapel->store().entries(band)) {
        k << QStringLiteral("%1:%2:%3:%4:%5:%6:%7").arg(pct(e.id)).arg(e.frequencyHz)
                 .arg(pct(e.mode)).arg(e.filterLowHz).arg(e.filterHighHz)
                 .arg(e.locked ? 1 : 0).arg(pct(e.name));
    }
    return QStringLiteral("bs_ist:%1,%2,%3,%4;").arg(pct(bandLabel(band)),
        pct(stapel->shownPlace(sid, band)), pct(stapel->store().specificId(band)),
        k.join(QLatin1Char('|')));
}

QString TciServer::notchIstZeile() const
{
    NotchModel* nm = m_model ? m_model->notchModel() : nullptr;
    if (!nm) { return QStringLiteral("notch_ist:0;"); }
    QStringList k;
    for (const Notch& n : nm->notches()) {
        k << QStringLiteral("%1:%2:%3:%4").arg(n.id)
                 .arg(static_cast<qint64>(std::llround(n.centerHz)))
                 .arg(static_cast<qint64>(std::llround(n.widthHz)))
                 .arg(n.active ? 1 : 0);
    }
    return QStringLiteral("notch_ist:%1,%2;")
        .arg(nm->globalEnabled() ? 1 : 0).arg(k.join(QLatin1Char('|')));
}

} // namespace Longpath
