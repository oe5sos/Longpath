// no-port-check: AetherSDR-derived Longpath file.  Transport lifecycle
// (start/stop/onNewConnection/onClientDisconnected) is adapted from
// AetherSDR src/core/TciServer.{h,cpp} [@0cd4559]; Longpath diverges in
// bind address, double-start contract, signal set, and client table type.
// Registered in docs/attribution/aethersdr-reconciliation.md.

// src/core/TciServer.h  (Longpath)
// Longpath-original — TCI WebSocket server.
//
// Transport pattern ported from AetherSDR src/core/TciServer.{h,cpp} [@0cd4559].
// Per-client field set condensed from Thetis TCIServer.cs:684-790 [v2.10.3.13]
// (49 Thetis fields → 14 Longpath fields; see TciClientSession.h for the
// detailed divergence rationale).
//
// Key Longpath divergences from AetherSDR:
//   - Bind address: QHostAddress::LocalHost (AetherSDR binds to Any).
//     Per design doc Q7 lock-in — TCI is a local-process IPC bus in Longpath.
//   - double-start contract: returns false + logs warning (AetherSDR returns
//     true, treating double-start as idempotent).
//   - Signals: finer-grained clientConnected / clientDisconnected carrying
//     QWebSocket* (AetherSDR emits clientCountChanged(int) only).
//   - Client table: QHash<QWebSocket*, shared_ptr<TciClientSession>> instead of
//     QList<ClientState> — O(1) lookup by socket pointer in disconnect handler.
//
// Modification history (Longpath):
//   2026-05-10 — Phase 3J-1 Task 2.1 by J.J. Boyd (KG4VCF);
//                AI-assisted transformation via Anthropic Claude Code.
//   2026-09-17 — MOX release on client loss (NereusSDR-original, no Thetis
//                equivalent — Thetis's ClientDisconnectedHandler only
//                refreshes stream state). The server remembers which client
//                keyed the radio through `trx:N,true` and unkeys it when
//                that client's socket goes away. Prompted by a review of
//                other station protocols (2026-09-17), where transmit is a
//                lease with a heartbeat; this is the smallest version of
//                the same rule. Martin Fischer, AI-assisted via Anthropic
//                Claude.

#pragma once
#ifdef HAVE_WEBSOCKETS

#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QVector>
#include <array>
#include <functional>
#include <memory>
#include <utility>

#include "TciClientSession.h"
#include "core/GridsGearbeitet.h"
#include "core/WorkedBefore.h"
#include "core/HoehenprofilAbfrage.h"
#include "core/sat/SatelliteTracker.h"
#include <QPointer>
#include "core/audio/AudioRingSpsc.h"

class QWebSocketServer;
class QWebSocket;
class QTimer;
class QDateTime;

class QImage;

namespace Longpath { struct Ft8PlaetzeStand; }

namespace Longpath {

struct Ft8Gehoert;
struct WsprSpot;

class Bakenmonitor;
class RadioModel;
class RxChannel;
class SliceModel;
class TciProtocol;

// TCI WebSocket server — exposes radio state over the ExpertSDR3 TCI protocol.
//
// Lifecycle:
//   start(port)  — bind QWebSocketServer to LocalHost:port; 0 = ephemeral.
//   stop()       — close all client sockets + the server socket.
//   isRunning()  — true between a successful start() and the next stop().
//
// Threading: all methods must be called from the thread that owns this object
// (the main GUI thread in the current Longpath architecture).  QWebSocket
// callbacks fire on the same thread via the Qt event loop.
class TciServer : public QObject {
    Q_OBJECT

public:
    explicit TciServer(RadioModel* model, QObject* parent = nullptr);
    ~TciServer() override;

    // Start listening on the given port.  Pass 0 to let the OS assign a port.
    // Returns true if the server started listening; false on failure or if
    // the server is already running (double-start is rejected).
    //
    // Default bind address is loopback (127.0.0.1).  Phase 3J-1 closeout
    // Item 1 (2026-05-12) adds the overload that takes an explicit
    // QHostAddress so the operator can bind to a specific NIC or to all
    // IPv4 interfaces (0.0.0.0).  The Setup → CAT/Network/TCI bind-
    // interface dropdown writes `TciServerBindAddress` to AppSettings;
    // MainWindow reads it and passes the resolved QHostAddress to this
    // overload at start time.
    bool start(quint16 port = 50001);
    bool start(const QHostAddress& bindAddress, quint16 port);

    // Stop the server and disconnect all clients.
    void stop();

    bool    isRunning()   const;
    quint16 port()        const;
    int     clientCount() const { return m_clients.size(); }

    // Phase 16 Task 16.3 (sub-commit b): sum of audioResamplers.size() across
    // all connected sessions.  Exposed for lifecycle test assertions.
    int totalResamplerInstances() const;

    // ── FT8-Funde an die App (2026-12-08) ───────────────────────────────
    //
    // Jede Dekodierung des FT8-Fensters (Ft8KartenBruecke::gehoert) geht
    // als `ft8_fund:` an die Clients, die sich mit `ft8_fund:1;`
    // angemeldet haben. Die letzten kFt8FundVorrat Zeilen bleiben liegen
    // und gehen bei der Anmeldung zuerst hinaus. Nur lesen.
    void meldeFt8Fund(const Ft8Gehoert& g);
    // „Also" -- FT8 auf weiteren Baendern (2026-12-15). Die Funde dort
    // gehen als ft8_also_fund:<platz>,<Felder wie ft8_fund>; an dieselben
    // Abonnenten; ein geaenderter Stand als ft8_also_ist:...; (siehe Handler).
    void meldeFt8AlsoFund(int platz, const Ft8Gehoert& g);
    void meldeFt8AlsoStand();
    // CW-/RTTY-Dekoder fuer die App (2026-12-12): was das Applet zeigt,
    // als dekoder_text:<cw|rtty>,<prozentkodiert>; an `dekoder:1;`-Abonnenten,
    // die Statuszeile als dekoder_status:. Die letzten kDekoderVorrat
    // Zeichen je Art gehen bei der Anmeldung als dekoder_vorrat: hinaus.
    void meldeDekoderText(const QString& art, const QString& text);
    void meldeDekoderStatus(const QString& art, const QString& status);
    // Der Mitschreiben-Knopf des Transcript-Panels (2026-12-14): asr_ist:<0|1>;
    // an die Dekoder-Abonnenten und beim Abo.
    void meldeAsrSchalter(bool an);
    // CPU-Anzeige der Fussleiste (2026-12-15): cpu_ist:<ganze %>; an die
    // Dekoder-Abonnenten und beim Abo -- derselbe geglaettete Wert wie die
    // SystemTile am Mac, nur wenn sich die ganze Zahl aendert.
    void meldeCpu(double prozent);
    // Die zwei Warnplaetze der Fussleiste (2026-12-15): warn_ist:<adcs>,<rot>,<keinMikro>;
    // <adcs> wie das OVERLOAD-Feld ("0", "0/1", leer = ruhig), <rot> 0|1
    // (Thetis red_warning), <keinMikro> 0|1 (Platz MIC zeigt NO MIC).
    // An die Dekoder-Abonnenten und beim Abo, nur bei Aenderung.
    void meldeUebersteuerung(const QString& adcs, bool rot);
    void meldeKeinMikro(bool ausgefallen);
    // PSK31 (art psk), APRS und SSTV fuer die App (2026-12-13). PSK-Text und
    // alle Statuszeilen laufen ueber dekoder_text:/dekoder_status:, dazu:
    //     aprs_rahmen:<zeit>,<quelle%>,<ziel%>,<pfad%>,<inhalt%>;
    //     sstv_bild:<modus%>,<1 komplett|0>,<base64 JPEG>;
    // Bei `dekoder:1;` gehen die letzten kAprsVorrat Rahmen und die letzten
    // kSstvVorrat Bilder zuerst hinaus.
    void meldeAprsRahmen(const QString& zeit, const QString& quelle, const QString& ziel,
                         const QString& pfad, const QString& inhalt);
    void meldeSstvBild(const QImage& bild, const QString& modus, bool komplett);
    // FT8 Slots fuer die App (2026-12-13), nur lesen. `ft8_plaetze:1;` ->
    //     ft8_platz:<nr>,<partner%>,<land%>,<tonHz>,<zug%>,<gesendet>,<empfangen>,<stufe>;
    //     ft8_wartend:<partner%>,<land%>,<snr>;
    //     ft8_plaetze_ok:<plaetzeGesamt>,<sendet 0|1>;   (Schluss jedes Standes)
    void meldeFt8Plaetze(const Ft8PlaetzeStand& stand);
    static QStringList ft8PlaetzeZeilen(const Ft8PlaetzeStand& stand);
    static QString sstvBildZeile(const QImage& bild, const QString& modus, bool komplett);
    // WSPR-Funde fuer die App (2026-12-13), wie ft8_fund: an Abonnenten von
    // `wspr_fund:1;`:
    //     wspr_fund:<fenster epoch s>,<snr>,<dt>,<freq mhz>,<drift>,<call%>,<loc%>,<dBm|->;
    //     wspr_slot:<fenster epoch s>,<anzahl>;   (nach jedem Fenster, auch leer)
    //     wspr_status:<text%>;                    (Statuszeile des Applets)
    // Die letzten kWsprFundVorrat Zeilen gehen bei der Anmeldung zuerst hinaus.
    void meldeWsprFenster(const QDateTime& start, const QVector<WsprSpot>& funde);
    void meldeWsprStatus(const QString& text);
    static QString wsprFundZeile(const QDateTime& start, const WsprSpot& s);
    static constexpr int kDekoderVorrat = 2000;
    static constexpr int kAprsVorrat = 100;
    static constexpr int kSstvVorrat = 4;
    static QString ft8FundZeile(const Ft8Gehoert& g, bool anMich, bool neuesGrid);
    static bool ft8AnMich(const QString& nachricht);
    void appGridsNachlesen();
    static constexpr int kFt8FundVorrat = 400;
    static constexpr int kWsprFundVorrat = 200;
    int wsprFundVorrat() const { return m_wsprFunde.size(); }
    int ft8FundVorrat() const { return m_ft8Funde.size(); }
    // Die Statuszeile des FT8-Fensters (2026-12-08): `ft8_status:;` ->
    // `ft8_status_ist:<text>;`. Die Quelle setzt MainWindow (der Server
    // kennt die Oberflaeche nicht); ohne Quelle ist der Text leer.
    void setFt8StatusQuelle(std::function<QString()> quelle) { m_ft8StatusQuelle = std::move(quelle); }
    // Stand von „Also" fuer ft8_also_ist: (2026-12-15), siehe Ft8Applet::alsoStandFuerTci.
    void setFt8AlsoQuelle(std::function<QString()> quelle) { m_ft8AlsoQuelle = std::move(quelle); }
    // `ft8_durchgaenge:<1..3>;` stellt „Passes" (Ft8/Durchgaenge) ueber
    // dieses Ziel (MainWindow -> FT8-Fenster); ohne Ziel die Einstellung.
    void setFt8DurchgaengeZiel(std::function<void(int)> ziel) { m_ft8DurchgaengeZiel = std::move(ziel); }
    // `log_worked:<ruf>;` (2026-12-08): die „worked"-Zeile des Rotor/Log-
    // Panels (RotorLogbookPanel::workedSummary) und die Flagge (flagFor).
    // Quelle setzt MainWindow.
    void setWorkedQuelle(std::function<std::pair<WorkedSummary, QString>(const QString&)> quelle) { m_workedQuelle = std::move(quelle); }
    // TCI `log_qrz:` (2026-12-08): was das Rotor/Log-Panel schon ueber ein
    // Rufzeichen weiss (QRZ-Cache) -> (Stationszeile, Locator); leer = nichts.
    // Fragt QRZ NICHT selbst (RufzeichenAuskunft.h: eine Stelle fragt).
    void setQrzQuelle(std::function<std::pair<QString, QString>(const QString&)> quelle) { m_qrzQuelle = std::move(quelle); }
    // Viertes Feld von `log_qrz_ist` (2026-12-09): die QRZ-Foto-Adresse aus
    // demselben Cache, fuer „Show QRZ photos" der App. Nur https, ohne
    // Komma/Semikolon, hoechstens 300 Zeichen -- sonst leer, nie gekuerzt
    // (eine gekuerzte Adresse waere eine andere).
    void setQrzFotoQuelle(std::function<QString(const QString&)> quelle) { m_qrzFotoQuelle = std::move(quelle); }
    /// log_upload (2026-12-14): wie viele Kontakte noch auf den Upload
    /// warten, je eingerichtetem Dienst ("QRZ" -> 2). Nur lesen.
    void setUploadStandQuelle(std::function<QVector<QPair<QString, int>>()> quelle) { m_uploadStandQuelle = std::move(quelle); }
    // Bakenmonitor fuer die App (2026-12-12): MainWindow fuehrt die Befehle
    // aus ("start", "stop", "band" mit 0..4 oder -1 = Auto) und meldet den
    // Stand als fertige Zeile, siehe bakenIstZeile().
    void setBakenBefehl(std::function<void(const QString&, int)> befehl) { m_bakenBefehl = std::move(befehl); }
    void meldeBaken(const QString& zeile);
    static QString bakenIstZeile(const Bakenmonitor& m, int gezeigtesBand,
                                 const QString& meldung, const QString& empfaenger, qint64 jetztMs);
    static QString bakenPlanZeile();
    // Eigenen Locator setzen (`station_grid:<loc>;`, 2026-12-11): ins Rotor/Log-
    // Panel wie „Your locator…". Ohne Ziel schreibt der Server den Schluessel.
    void setEigenerLocatorZiel(std::function<void(const QString&)> ziel) { m_eigenerLocatorZiel = std::move(ziel); }

    // Absagen der Kiwi-Ziele an die App (kiwi_err:). Protokolltexte, keine
    // Beschriftung am Mac -- darum hier und nicht in src/gui.
    static QString kiwiUnbekannt()     { return QStringLiteral("kein solcher Kiwi"); }
    static QString kiwiNichtAngelegt() { return QStringLiteral("nicht angelegt"); }

    // ── Kiwi-Wasserfallstreifen fuer die App (2026-12-12) ───────────────
    //
    // Dieselben Streifen wie am Mac (KIWI WATERFALLS und „Mein Signal am
    // Kiwi“ unter dem Panadapter), mit derselben Bedienung ohne Senden:
    // Sound, Solo, ⏻, Zoom ±. Der Server kennt die Oberflaeche nicht:
    // MainWindow setzt Quelle und Ziel und reicht die Zeilen herein.
    struct KiwiStreifen {
        QString id;
        QString name;
        bool ton{false};     // zu hoeren (Sound eingerastet)
        bool an{true};       // ⏻ ein
        bool eigen{false};   // der Kiwi von „Mein Signal“
        int volDb{0};        // Lautstaerke wie der Regler im Kiwi-Panel
    };
    // 2026-12-12: Verzeichnis, Hinzufuegen, Schliessen, Lautstaerke aus der
    // App. befehl "dir" (args leer), "add" (endpoint, name), "close" (id),
    // "vol" (id, dB). Rueckgabe leer = angenommen, sonst der Grund.
    void setKiwiZusatz(std::function<QString(const QString&, const QStringList&)> z) { m_kiwiZusatz = std::move(z); }
    // Das geholte Verzeichnis an die App: je Kiwi
    //   kiwi_dir:<nr>,<endpoint>,<name>,<km>,<users>,<max>;  dann kiwi_dirs:<n>;
    // oder bei Fehler kiwi_err:dir,,<grund>;
    struct KiwiVerzeichnisEintrag { QString endpoint, name; int km{-1}, users{0}, usersMax{0}; };
    void kiwiVerzeichnis(const QVector<KiwiVerzeichnisEintrag>& liste, const QString& fehler);
    // Kiwi-Ton (24 kHz stereo float, wie decodedAudioReady) an die Sitzungen
    // mit `kiwi_ton:1;` -- als RX-Audio-Rahmen, Empfaenger 8, mono 12 kHz int16.
    // Nur EIN Kiwi auf einmal: der zuerst laufende, bis er 1 s schweigt.
    void kiwiTon(const QString& id, const QByteArray& pcm24kStereoFloat, float faktor);
    static constexpr int kKiwiTonEmpfaenger = 8;
    void setKiwiStreifenQuelle(std::function<QVector<KiwiStreifen>()> quelle) { m_kiwiStreifenQuelle = std::move(quelle); }
    // 2026-12-12: sat_sicht; -- die Satelliten ueber dem Horizont fuer die
    // QSO Map der App, wie QsoMapWindow::refreshSatellites (inView vom
    // eigenen Standort). Ohne Quelle antwortet der Server mit leerer Liste.
    void setSatQuelle(std::function<QVector<SatelliteSight>()> quelle) { m_satQuelle = std::move(quelle); }
    // befehl: "sound" (wert 0/1), "solo", "power" (0/1), "zoom" (+1/-1).
    // Rueckgabe leer = ausgefuehrt, sonst der Grund der Ablehnung.
    void setKiwiStreifenZiel(std::function<QString(const QString&, const QString&, int)> ziel) { m_kiwiStreifenZiel = std::move(ziel); }
    // Eine Wasserfallzeile vom Manager. Geht gedrosselt (kKiwiZeileMs je
    // Profil) an die Sitzungen mit `kiwi_wf:1;`; ohne Abo kostet sie nichts.
    void kiwiZeile(const QString& id, const QVector<float>& binsDbm, double lowHz, double highHz);
    // Liste, Ton oder Strom haben sich geaendert: alle Abonnenten bekommen
    // die Liste neu (zusammengefasst, hoechstens alle 200 ms).
    void kiwiStreifenGeaendert();
    static constexpr int kKiwiZeileMs = 250;   // 4 Zeilen/s wie am Mac (normal)
    static constexpr int kKiwiWerte = 256;
    // Eine Zeile auf kKiwiWerte Werte (Maximum je Abschnitt), je Wert ein
    // Byte: dBm + 200 (0..255), als Base64.
    static QString kiwiZeileRahmen(const QString& id, const QVector<float>& binsDbm,
                                   double lowHz, double highHz);

    // Empfangsmesswerte neben SignalAvg (2026-12-09), aus demselben Umlauf
    // wie die Instrumente (MeterPoller::readingUpdated): 0 = Signal Peak,
    // 1 = Signal Max Bin, 2 = Rauschflur, 3 = RADE-SNR in dB (seit
    // 2026-12-09 abends, `rx_rade_snr:0,<dB>;`, frisch < 3 s -- der
    // Decoder meldet nur, solange er synchron ist). Nur frische Werte (< 1 s) gehen
    // hinaus; ohne sie bleibt alles wie vorher (Avg in allen Feldern).
    void setRxMesswert(int art, double dbm);
    // Die Rahmen nach rx_channel_sensors fuer einen Avg-Wert: `_ex` mit
    // sig/avg/peak_bin wie Thetis TCIServer.cs:909-911 [v2.10.3.15]
    // (SIGNAL_STRENGTH, AVG_SIGNAL_STRENGTH, SIGNAL_MAX_BIN), dazu
    // `rx_rauschflur:0,<dBm>;` (Longpath), wenn ein Rauschflur vorliegt.
    QStringList rxZusatzRahmen(double avgDbm) const;

    // Phase 17: TX audio mutex status — 0 or 1 active TX clients.
    // Used by Phase 22 ClientChainApplet to render the TX badge.
    // Returns 1 when m_txAudioActiveClient is set and still connected;
    // 0 otherwise.
    int activeTxClientCount() const;

    // Phase 17: peer string of the active TX client, or empty when none.
    // Used by Phase 22 ClientChainApplet for per-client TX badge display.
    QString activeTxClientPeer() const;

    // Phase 22: ClientChainApplet enumerates clients per refresh tick.
    // Returns a snapshot of the client map. Const-correct; lifetimes managed
    // by TciServer (do NOT cache pointers across event-loop boundaries).
    QHash<QWebSocket*, std::shared_ptr<TciClientSession>> clients() const { return m_clients; }
    HoehenprofilAbfrage* profilAbfrageForTest() { return profilAbfrage(); }

    // Phase 22: returns the raw QWebSocket* of the active TX audio client,
    // or nullptr when no client holds the TX mutex.  Used by ClientChainApplet
    // to match the socket pointer from clients() for TX badge rendering.
    // QPointer::data() is safe here — caller is on the main thread.
    QWebSocket* activeTxAudioClient() const;

    // Test-only: return the number of bytes currently pending in the server-wide
    // TX audio ring.  Used by tst_tci_tx_mutex to verify frames landed without
    // needing a real TxChannel.
    int peekTxRingSize() const { return static_cast<int>(m_txAudioRing.usedBytes()); }

    // Override the ping interval (milliseconds) for testability.
    // Default 20000ms matches Thetis TCIServer.cs:2650 [v2.10.3.13] (1000 * 20).
    // Call before or after start(); if the timer is already running the new
    // interval takes effect immediately.
    void setPingIntervalMs(int ms);

    // Keyed-client watchdog (2026-09-17): while a client owns MOX it is
    // pinged every intervalMs and MOX is released after maxUnanswered pings
    // in a row went without a pong — a HUNG client (frozen event loop)
    // keeps its socket, so onClientDisconnected() alone would never fire.
    // Defaults: 1000 ms, 3 pings (≈ 3 s keyed with nobody home). Exposed
    // for tests; the app keeps the defaults.
    void setKeyedWatchdog(int intervalMs, int maxUnanswered);

    // Sendezeit-Deckel: Obergrenze für einen einzelnen, über TCI getasteten
    // Sendevorgang. 0 schaltet ihn ab. Der Wert stammt sonst aus der
    // Einstellung `TciMaxTransmitSeconds` (Vorgabe 180 s) — siehe die
    // ausführliche Begründung am Feld m_txTimeCap. Für Prüfstände, damit sie
    // nicht drei Minuten warten müssen.
    void setTxTimeCapSeconds(int seconds);
    int  txTimeCapSeconds() const { return m_txTimeCapSeconds; }

    // ── Fernzugriff: Token und Sendefreigabe (2026-09-30) ───────────────────
    //
    // Beides greift AUSSCHLIESSLICH für Verbindungen, die nicht von Loopback
    // kommen — Begründung an TciClientSession::fromLoopback. Ein Logger auf
    // demselben Rechner merkt von beidem nichts.
    //
    // Das Token liegt im CredentialStore (Schlüsselbund), nicht in den
    // Einstellungen: die Einstellungsdatei liegt im Klartext im Profil und
    // wandert in jedes Support-Bündel.
    static QString remoteToken();
    static bool    setRemoteToken(const QString& token);

    // Ein neues Token aus 160 Zufallsbits, als 32 Zeichen in Base32 ohne die
    // verwechselbaren 0/O/1/I — es soll notfalls abgetippt werden können.
    static QString generateRemoteToken();

    // Vergleichsform des Kopplungscodes: ohne Bindestriche, in Grossbuchstaben.
    // Wer ihn abtippt, soll ihn schreiben duerfen, wie er ihn liest.
    static QString normalisierterCode(const QString& roh);

    // Darf eine Verbindung aus dem NETZ senden? Ab Werk nein. Der Schalter
    // wirkt an beiden Stellen, an denen gesendet werden kann: dem trx-Weg und
    // der Annahme von TX-Ton. Nur eine zu sperren liesse den Sendeweg offen.
    static bool remoteLogAllowed();
    /// Darf aus dem Netz der ROTOR gedreht werden? Ab Werk NEIN.
    static bool remoteRotorAllowed();
    static bool remoteTxAllowed();

    // Test-only: bypass the RxChannel signal chain and inject audio directly
    // into the per-slice ring buffer.  Used by tst_tci_audio_roundtrip;
    // production code paths go through the Qt::DirectConnection signal at
    // RxChannel::audioFrameReady → TciServer::onAudioFrameReady.
    //
    // Audio thread safety: this method must only be called from the audio
    // thread (or in tests, the main test thread which substitutes for the
    // audio thread).  It delegates to onAudioFrameReady which writes only
    // to m_audioRing[slice] — the lock-free SPSC ring safe for one producer
    // (the caller) and one consumer (the main thread drain timer).
    void injectAudioFrameForTest(int slice, const float* L, const float* R,
                                 int n, int srcRate);

    // Phase 18 Task 18.1: test-only hook — bypass the RadioModel::rawIqData
    // signal chain and inject IQ directly.  Used by tst_tci_iq_roundtrip;
    // production code goes through the Qt::DirectConnection signal at
    // RadioModel::rawIqData → TciServer::onRawIqDataReceived.
    void injectRawIqForTest(const QVector<float>& interleavedIQ);

    // Phase 18 Task 18.1: count of sessions currently subscribed to IQ
    // stream for the given receiver index.  Exposed for test assertions.
    // Returns the number of connected clients whose iqStreamEnabled set
    // contains `receiver`, plus 1 if TciAlwaysStreamIq is True (simulating
    // the AlwaysStreamIQ override path).
    int activeIqSubscriberCount(int receiver) const;

    // Test-only: the shared TciProtocol whose pending-notification queue every
    // broadcast lands in before the 5 ms drain timer hands it to clients.
    // Exposed so broadcast tests can assert on frame CONTENT (which receiver a
    // frame addresses) rather than on signal-receiver counts, which cannot
    // distinguish "wired to the right slice" from "wired at all".  Same
    // unguarded test-hook convention as injectAudioFrameForTest above.
    TciProtocol* protocolForTest() const { return m_protocol.get(); }
    // Wer gerade als Taster gilt (m_moxOwner), fuer Tests, die auf die
    // Verarbeitung eines trx-Befehls warten muessen statt zu schlafen.
    // Out of line: QPointer<QWebSocket>::data() needs the complete type,
    // and this header only forward-declares QWebSocket (gcc refuses).
    QWebSocket* moxOwnerForTest() const;

    // Nur für Prüfstände: behandelt jede Verbindung so, als käme sie aus dem
    // Netz. Ohne diesen Haken ist die Sendesperre nicht prüfbar — im Testlauf
    // ist jeder Client Loopback, und `fromLoopback` schaltet die Sperre ab.
    //
    // Die Durchsicht am 2026-09-30 fand genau das: keine der drei Sperren
    // wurde von irgendeinem Prüfpunkt berührt, geprüft war nur der Getter
    // remoteTxAllowed(). An Martins Station hängt eine Antenne; die Naht, die
    // den Sender schützt, gehört unter Beobachtung.
    void setTreatAllClientsAsRemoteForTest(bool on) { m_alleAlsNetzFuerTest = on; }

signals:
    // asr:<0|1>; aus der App (2026-12-14): den Mitschreiben-Knopf druecken.
    void asrSchaltenGewuenscht(bool an);
    /// Kanalzug-Profil aus der App waehlen (2026-12-14, `strip_profil_waehle:`).
    /// MainWindow fuehrt es aus wie das Profilmenue im TxApplet.
    void stripProfilGewuenscht(const QString& name);
    /// Kanalzug ein/aus aus der App (2026-12-14, `strip_an:`), wie der
    /// Schalter „Strip" im TxApplet.
    void stripSchaltenGewuenscht(bool an);
    // WSPR-Knoepfe DEEP/REPORT aus der App (2026-12-14): name ist "deep" oder "report".
    void wsprSchalterGewuenscht(const QString& name, bool an);
    // ft8_also:<platz>,<hz>; aus der App (2026-12-15): wie die Auswahl
    // „Also" im FT8-Applet; hz 0 schaltet ab.
    void ft8AlsoGewuenscht(int platz, double hz);
    // tx_schalter:<VOX|MON|LEV|EQ|CFC|APD>,<0|1>; aus der App (2026-12-14).
    void txSchalterGewuenscht(const QString& name, bool an);
    // Ein Kontakt wurde aus der App bearbeitet oder geloescht (2026-12-12):
    // MainWindow laesst das Rotor/Log-Panel und ein offenes Logbuch neu
    // lesen, sonst ueberschriebe das Fenster die Aenderung beim naechsten
    // eigenen Speichern.
    void logbuchGeaendert();

    // Emitted after the server begins listening.  port is the actual bound port
    // (useful when start() was called with port=0).
    void serverStarted(quint16 port);

    // Der Bind ist gescheitert und ein Wiederversuch laeuft.
    //
    // Gibt es, weil ein gescheiterter Bind sonst nur eine Zeile im Log ist:
    // am 2026-10-02 wechselte der Rechner das Netz, die eingestellte feste
    // Adresse gab es nicht mehr, und der TCI-Server kam schlicht nicht hoch.
    // Fuer den Bediener sah das aus wie ein defektes Programm — die
    // Fernbedienung am Telefon fand nichts, und nirgends stand warum.
    void bindWartetAufAdresse(const QString& adresse, quint16 port,
                              const QString& grund);

    // Emitted after stop() completes and all clients have been disconnected.
    void serverStopped();

    // Emitted when a new TCI client connects.
    void clientConnected(QWebSocket* socket);

    // Emitted when a TCI client disconnects (cleanly or on error).
    void clientDisconnected(QWebSocket* socket);

    // Emitted when the TX audio mutex changes hands.
    // newOwner is null when no client holds the mutex (released or
    // disconnected); non-null when a client acquires it.
    // Phase 23: used by MainWindow::updateTciIndicator() for the
    // "On · N ▸TX" indicator state.
    void txAudioActiveClientChanged(QWebSocket* newOwner);

    // Emitted when the client that keyed the radio (trx:N,true) has gone
    // away while the radio was still keyed, and the server has unkeyed it
    // (2026-09-17). Carries the peer string for the log / a status line.
    // Also emitted when no RadioModel is installed (test path), so the
    // ownership bookkeeping can be checked without a radio.
    void moxReleasedOnClientLoss(const QString& peer);

    // Der Sendezeit-Deckel hat zugeschlagen: ein über TCI getasteter
    // Sendevorgang lief länger als erlaubt und wurde abgeworfen. Trägt die
    // Gegenstelle und die abgelaufene Grenze, damit die Oberfläche es dem
    // Bediener sagen kann — ein stiller Abwurf wäre nur ein zweites Rätsel.
    void moxReleasedOnTimeCap(const QString& peer, int seconds);

    // Emitted when the server fails to bind.
    void errorOccurred(const QString& errStr);

    // Phase 3J-1 closeout Item 2 (2026-05-12): per-message firehose for the
    // Setup -> CAT/Network/TCI "Show Log..." viewer.  Emitted from
    // onTextMessageReceived (direction="in") and from each per-client drain
    // sendTextMessage (direction="out").  TX_CHRONO timing frames at
    // ~47/sec are intentionally NOT emitted -- they would flood the log
    // and aren't useful for diagnosing TCI protocol issues.
    //   direction: "in"  -> client -> server
    //              "out" -> server -> client
    //   peer:      "host:port" of the relevant client; empty string for
    //              broadcast emissions where the per-client peer isn't
    //              singular (presently no such case -- always one peer).
    //   text:      the TCI line minus the trailing ';' separator
    //   epochMs:   QDateTime::currentMSecsSinceEpoch() at emit time
    void messageLogged(const QString& direction,
                       const QString& peer,
                       const QString& text,
                       qint64 epochMs);

private slots:
    // From AetherSDR src/core/TciServer.cpp:247-273 [@0cd4559] — accept loop
    void onNewConnection();

    // From AetherSDR src/core/TciServer.cpp:275+ [@0cd4559] — cleanup on disconnect
    void onClientDisconnected();

    // Keyed-client watchdog (2026-09-17): a pong from the MOX owner resets
    // its unanswered-ping count; the watchdog tick pings the owner and
    // releases MOX once too many pings went unanswered.
    void onPong(quint64 elapsedTime, const QByteArray& payload);
    void onKeyedWatchdogTick();

    // Text-frame handler — Phase 3 Task 3.2 wires TciProtocol dispatch here.
    void onTextMessageReceived(const QString& msg);

    // Binary-frame handler — Phase 17 wires TX audio + IQ inbound here.
    void onBinaryMessageReceived(const QByteArray& data);

    // Phase 16 Task 16.3 (sub-commit c): RX audio tap.
    // Connected to RxChannel::audioFrameReady with Qt::DirectConnection so the
    // slot fires on the audio/DSP thread. The slot interleaves L/R and pushes
    // bytes into m_audioRing[slice] using tryPushCopy (non-blocking; safe for RT).
    //
    // RxChannel::audioFrameReady(int slice, const float* L, const float* R,
    //                             int n, int srcRate)
    void onAudioFrameReady(int slice, const float* L, const float* R,
                           int n, int srcRate);

    // Phase 16 Task 16.3 (sub-commit b): audio subscription + resampler lifecycle.
    // Intercepts audio_start:N; / audio_stop:N; commands in onTextMessageReceived
    // BEFORE handing to TciProtocol (which has no concept of client sessions).
    // From Thetis TCIServer.cs:4406-4440 [v2.10.3.13] — audio_start/stop handlers.
    void handleAudioSubscribe(std::shared_ptr<TciClientSession>& session, int rx);
    void handleAudioUnsubscribe(std::shared_ptr<TciClientSession>& session, int rx);

    // Phase 18 Task 18.1: IQ binary stream tap.
    // Connected to RadioModel::rawIqData with Qt::DirectConnection.
    // Applies IQSwap, then broadcasts IQ frames to subscribed clients.
    // From Thetis TCIServer.cs:5397-5435 [v2.10.3.13] — wantsIQStream +
    // PublishIQSamples.
    void onRawIqDataReceived(const QVector<float>& interleavedIQ);

    // Fertig gerechnetes Spektrum an die Clients, die eines abonniert haben.
    // Hängt an RadioModel::spektrumBereit — der Server rechnet also nichts
    // zusätzlich, er gibt weiter, was der Panadapter ohnehin bekommt, gleich
    // welches Gerät es gerechnet hat (FFTEngine, Flex, SunSDR). Verdichtung
    // auf die Bildpunktzahl des Clients und Drosselung auf dessen Bildrate
    // passieren dort; Begründung an der Implementierung.
    //
    // `spanneHz`: die Breite, die die Bins zusammen abdecken; 0 = unbekannt,
    // dann gilt die zuletzt vom Gerät gemeldete I/Q-Abtastrate.
    // `mitteHz`: Frequenz der Bildmitte, 0 = unbekannt (dann der
    // Strom-Mittelpunkt des Zuteilers). Wird als `spectrum_centre:` gemeldet,
    // weil `dds:` bei Longpath das VFO ist und an der Flex nie die Mitte.
    void onSpektrumBereit(int rx, const QVector<float>& binsDbm, int spanneHz,
                          double mitteHz);

    // Destroys all RESAMPLEF instances for the given session and clears the map.
    // Called from onClientDisconnected and stop().
    void cleanupResamplers(std::shared_ptr<TciClientSession>& session);

private:
    // Ab hier wieder gewöhnliche Mitglieder: der Block darüber ist
    // `private slots:`, und eine Membervariable darin lässt moc scheitern
    // ("Not a signal or slot declaration").

    // Bis 2026-11-03 stand hier ensureFftTap(): ein nachgeholter Abgriff an
    // `m_model->fftEngine()`, also an der FFTEngine von Strom 0. Der war an
    // der Flex und an der SunSDR tot (siehe RadioModel::meldeSpektrum) und
    // meldete trotzdem Erfolg. Jetzt hängt der Server beim Start am Modell,
    // das es beim Serverstart — anders als die Engine — längst gibt.

    // Phase 3J-1 review P2.3: connect RX audio tap (RxChannel::audioFrameReady
    // → onAudioFrameReady) and IQ tap (RadioModel::rawIqData →
    // onRawIqDataReceived).  Called from BOTH the constructor AND start() so
    // that a stop() → start() cycle reconnects the taps that stop() severs.
    //
    // If WDSP is not yet initialized at call time, defers the audio tap via
    // WdspEngine::initializedChanged (same lazy-connect path as the constructor
    // originally used).  The IQ tap is always eager (RadioModel is always ready
    // when TciServer is constructed/started).
    //
    // Idempotent: if the taps are already connected (m_audioTapSources non-empty
    // / m_iqTapConnected true) this method is a no-op.
    void hookAudioAndIqTaps();

    // ── Phase 3J-1 closeout (2026-05-22): SliceModel broadcast wireup ────────
    //
    // hookSliceBroadcasts wires each existing SliceModel signal into the
    // TciProtocol broadcast queue, then subscribes to RadioModel::sliceAdded
    // so future slices are wired automatically.  Idempotent via
    // m_broadcastWiredSlices: re-calling on a slice already wired is a no-op.
    //
    // Mirrors Thetis TCIServer.cs:6730-6790 [v2.10.3.15]: TCIServer subscribes
    // to ~40 Console events (FilterChangedHandlers, NRChangedHandlers,
    // VfoALockChangedHandlers, ...) and routes each to OnXxxChanged which
    // calls sendXxx.  Longpath per-slice signals route through SliceModel.
    //
    // wireSliceForBroadcast handles the per-slice signal-to-frame mapping.
    // Bench bug fix 2026-05-22: without this, operator-side VFO/mode/filter
    // changes never propagate to connected TCI clients.
    void hookSliceBroadcasts();
    void wireSliceForBroadcast(SliceModel* slice, int rxIndex);

    /// Does this slice currently drive the transmitter?
    ///
    /// Codex review round 6, PR #293. tx_frequency must come from the slice
    /// TxSliceArbiter has bound TX to, not from slice 0. Before 3F they were
    /// always the same slice and the distinction did not exist.
    bool sliceDrivesTx(int sliceId) const;

    // hookGlobalBroadcasts wires the radio-global signals that aren't tied to
    // a specific slice: MOX, TUN, AF volume, MON enable/volume, IQ sample
    // rate, connection state (Power on/off).  Mirrors the radio-global
    // ChangedHandlers from Thetis TCIServer.cs:6727-6788 [v2.10.3.15] that
    // hookSliceBroadcasts doesn't cover.  Called from constructor and start()
    // (after stop() severs all RadioModel -> this connections).  Idempotency
    // via m_globalBroadcastsWired -- re-calling is a no-op except after stop()
    // which resets the flag.
    void hookGlobalBroadcasts();

    // ── Phase 3J-1 bench fix (2026-05-10): TX_CHRONO frame senders ───────────
    //
    // Start/stop the TX_CHRONO timer when a TCI client acquires/releases the
    // TX audio mutex.  See m_txChronoTimer doc-comment for the full
    // narrative on why this is required for WSJT-X compatibility.

    /// Start the TX_CHRONO timer.  Sends an immediate frame so the client
    /// can begin TX audio without waiting for the first 21 ms period.
    void startTxChrono(QWebSocket* client, int trx);

    /// Stop the TX_CHRONO timer and clear m_txChronoClient.  Safe to call
    /// even when the timer isn't running.
    void stopTxChrono();

    /// Emit a single header-only TX_CHRONO frame to `client`.
    /// From Thetis TCIServer.cs:5530-5533 [v2.10.3.13] —
    /// sendBinaryFrame(buildStreamPayload(receiver, sampleRate, sampleType,
    /// requestLength, TCIStreamType.TX_CHRONO, channels, Array.Empty<byte>())).
    void sendTxChronoFrame(QWebSocket* client);

private:
    // Phase 3J-1 closeout Item 9 (2026-05-12): QPointer instead of raw
    // pointer.  TciServer outlives in normal operation, but during
    // MainWindow's child destruction (deleteChildren walk) RadioModel
    // may die before TciServer if it was added as a child first.  When
    // ~TciServer -> stop() then runs QObject::disconnect(m_model, ...)
    // on the dangling raw pointer, the QObject::d pointer dereference
    // segfaults (crash report 2026-05-12 15:29 at TciServer.cpp:579).
    // QPointer auto-nulls on the watched object's destruction, so the
    // existing `if (m_model)` guard now actually does what it looks
    // like it does.  No other access pattern changes -- QPointer has
    // implicit conversion to T* for member access.
    QPointer<RadioModel> m_model;
    QWebSocketServer*  m_server{nullptr};

    // ── Gearbeitete Grossfelder fuer die App (2026-12-08) ───────────────────
    //
    // spot_zeile Feld 13 sagt der App, ob ein FT8-Locator noch nicht im
    // Logbuch steht -- dieselbe Frage wie Ft8Applet::m_grids. Gelesen wird
    // beim ersten spots:-Abruf und wieder, sobald sich logbook.adi aendert
    // (Groesse oder Zeitstempel); ein neues QSO ist damit beim naechsten
    // Abruf drin, ohne die Datei je Abruf zu lesen.
    GridsGearbeitet m_appGrids;
    qint64          m_appGridsGroesse{-1};
    qint64          m_appGridsZeit{-1};

    // ── Wiederversuch nach gescheitertem listen() ───────────────────────────
    //
    // Ein Bind kann aus Gruenden scheitern, die von selbst vergehen: die
    // Netzadresse ist beim Start noch nicht da (WLAN haengt noch), sie
    // verschwindet beim Netzwechsel, oder ein anderer Prozess haelt den Port
    // noch einen Augenblick. Ohne Wiederversuch bleibt der Server fuer immer
    // unten, auch wenn die Ursache nach zwei Sekunden weg ist.
    QTimer*      m_bindWiederversuch{nullptr};
    QHostAddress m_bindWunschAdresse;
    quint16      m_bindWunschPort{0};
    int          m_bindFehlversuche{0};

    void bindWiederversuchPlanen(const QHostAddress& adresse, quint16 port,
                                 const QString& grund);
    void bindWiederversuchAbbrechen();
    QHash<QWebSocket*, std::shared_ptr<TciClientSession>> m_clients;

    QTimer* m_pingTimer{nullptr};

    // Phase 14: shared drain timer; fires every 5ms and pumps queued frames
    // from each client's TciSendQueue in priority order (Urgent > Binary >
    // Control), capped at kDrainMaxPerTick frames per client per tick.
    // Mirrors Thetis's per-client sender thread + AutoResetEvent (WaitOne 20ms)
    // at TCIServer.cs:1754-1795 [v2.10.3.13]; Longpath uses a single shared
    // timer on the event loop instead of per-client threads.
    QTimer* m_drainTimer{nullptr};

    // From design doc §1 — TciServer owns one TciProtocol; it is the shared
    // dispatch engine across all clients (single-instance, transport-blind).
    std::unique_ptr<TciProtocol> m_protocol;

    // From Thetis TCIServer.cs:2650 [v2.10.3.13] — 1000 * 20 = 20000ms.
    // Thetis comment: "per websock spec ping frames are every 20 seconds."
    int m_pingIntervalMs{20000};

    // Phase 16 Task 16.3 (sub-commit c): per-slice RX audio ring buffers.
    // The audio thread (DSP worker) pushes interleaved stereo F32 samples via
    // onAudioFrameReady() using tryPushCopy (non-blocking).  The 5ms drain
    // timer on the main thread pops bytes and sends TCI binary frames.
    //
    // Capacity 131072 bytes = ~341ms of 48kHz stereo F32 (48000 * 2ch * 4B = 384kB/s).
    // This gives ~341ms headroom against a 5ms drain period — well above the
    // ratio needed to absorb event-loop latency spikes.
    //
    // kMaxTciRxSlices: we support slice 0 and slice 1 (RX1 + RX2).
    static constexpr int kMaxTciRxSlices = 2;
    std::array<AudioRingSpsc<131072>, kMaxTciRxSlices> m_audioRing;

    // Phase 3J-1 closeout Item 12 (2026-05-12): per-slice RX gain applied
    // to the audio drained from m_audioRing BEFORE the resample + encode.
    // Driven by the TciApplet "Slice A gain" slider (currently slice 0 only;
    // future per-slice sliders would extend to slice 1).  Default 1.0
    // (0 dB, no attenuation).  Independent of the radio's AF Gain (which
    // affects WDSP RXA PanelGain1 / the speaker bus) -- this is a TCI-only
    // trim on the audio going OUT to TCI clients.
    std::array<std::atomic<float>, kMaxTciRxSlices> m_sliceRxGainLinear;

    // Phase 3J-1 closeout Item 13 (2026-05-12): per-slice RX audio peak,
    // updated after gain multiply in the drain loop and read by the
    // TciApplet refresh timer to drive the slice-A level meter.  Replaces
    // the placeholder sine-wave animation.
    std::array<std::atomic<float>, kMaxTciRxSlices> m_sliceRxPeakAbs;
public:
    void setSliceRxGainLinear(int rx, float lin) {
        if (rx >= 0 && rx < kMaxTciRxSlices) {
            m_sliceRxGainLinear[rx].store(lin, std::memory_order_release);
        }
    }
    float sliceRxPeakAbs(int rx) const {
        if (rx >= 0 && rx < kMaxTciRxSlices) {
            return m_sliceRxPeakAbs[rx].load(std::memory_order_acquire);
        }
        return 0.0f;
    }

    // Phase 3J-1 closeout Items 11+13 (2026-05-12): forwarders to TxChannel
    // so TciApplet doesn't have to traverse RadioModel -> WdspEngine ->
    // txChannel(kTxChannelId).  Safe before WDSP init; setter is a no-op, getter
    // returns 0 if the TX channel isn't up yet.
    void setTciTxGainLinear(float lin);
    float tciTxPeakAbs() const;
private:

    // Scratch buffer for deinterleaving + resampling in the drain loop.
    // Max samples per drain tick = audioStreamSamples (default 2048) * channels (2).
    // We size for the largest legal audioStreamSamples (2048) * 2 channels.
    static constexpr int kMaxDrainSamples = 2048 * 2;
    std::array<float, kMaxDrainSamples> m_drainScratch{};

    // Handle for the WdspEngine::initializedChanged connection so we can
    // disconnect it if TciServer is destroyed before WDSP initializes.
    QMetaObject::Connection m_wdspInitConn;

    // Phase 26 review finding #4: track connected RxChannel audio-tap sources
    // so stop() can explicitly sever Qt::DirectConnection slots before any
    // TciServer state is torn down.  A DirectConnection from the DSP thread
    // could race with destruction if the signal fires after m_clients is
    // cleared but before the TciServer stack frame is gone.
    //
    // 2026-05-17 crash fix: was QSet<RxChannel*> — raw pointers.  WdspEngine
    // destroys RxChannels on disconnect-from-radio, but nothing pruned this
    // set, leaving dangling raw pointers.  On the next stop() (typically at
    // app exit) the disconnect loop dereferenced freed memory and SIGSEGV'd.
    // QPointer is Qt's guarded pointer: it auto-nulls when the underlying
    // QObject is destroyed (zero-overhead hook into QObject::~QObject), so
    // the stop() loop can skip dead entries safely.  We still do NOT own
    // these channels — WdspEngine remains the owner.
    //
    // QVector rather than QSet because QPointer has no built-in qHash; the
    // set is always 0 or 1 entry in practice (single RX channel until 3F),
    // so the linear-scan dedupe in hookAudioAndIqTaps is free.
    QVector<QPointer<RxChannel>> m_audioTapSources;

    // Phase 3J-1 closeout (2026-05-22): tracks slices that have had their
    // local-broadcast signals wired by wireSliceForBroadcast.  QPointer
    // auto-nulls when the underlying SliceModel is destroyed, mirroring
    // the safety guarantee on m_audioTapSources.  hookSliceBroadcasts
    // skips slices already present in this set so re-calling on
    // stop()/start() is a no-op (slice signals are also auto-disconnected
    // when the SliceModel goes away, so no manual disconnect required).
    QVector<QPointer<SliceModel>> m_broadcastWiredSlices;
    QHash<QString, QString> m_dekoderVorrat;   // art -> letzte Zeichen
    QHash<QString, QString> m_dekoderStatus;   // art -> letzte Statuszeile
    int m_asrSchalter{-1};
    int m_cpuProzent{-1};                      // -1 = nie gemeldet
    QString m_ovlAdcs;
    bool m_ovlRot{false};
    bool m_keinMikro{false};
    bool m_warnGemeldet{false};
    QString warnZeile() const;
    void meldeWarn();                     // -1 = nie gemeldet
    QStringList m_aprsRahmen;   // juengste aprs_rahmen:-Zeilen, aelteste vorne
    QStringList m_sstvBilder;
    QStringList m_ft8Plaetze;
    int         m_zeroBeatTrx{0};      // zero_beat: der zuletzt gefragte Empfaenger
    // log_import (2026-12-14): eine ADIF-Datei aus der App, in Stuecken.
    // Immer nur ein Import zugleich; was laenger als 10 min liegt, verfaellt.
    struct LogImport {
        QString     id;
        const void* von{nullptr};
        int         teile{0};
        int         naechster{0};
        QByteArray  b64;
        QByteArray  adif;      // fertig zusammengesetzt, wartet auf log_import_ok
        qint64      seit{0};
    } m_logImport;
    // log_sota (2026-12-14): SOTA-Aktivierungsliste aus der App, wie
    // Logbook > SOTA... am Mac: Vorschlaege, Auswahl, erst dann schreiben.
    struct LogSota {
        QString     id;
        const void* von{nullptr};
        int         teile{0};
        int         naechster{0};
        QByteArray  b64;
        QStringList datensaetze;   // toAdifRecord je Vorschlag (Wiederfinden)
        QStringList gipfel;        // MY_SOTA_REF je Vorschlag
        QStringList gegenGipfel;   // SOTA_REF je Vorschlag (S2S), sonst leer
        qint64      seit{0};
    } m_logSota;
    qint64      m_letztesBuendel{0};   // support_bundle: hoechstens je 30 s   // die Zeilen des letzten Standes   // juengste sstv_bild:-Zeilen, aelteste vorne
    void dekoderAnAbonnenten(const QString& zeile);
    QStringList m_ft8Funde;   // juengste FT8-Funde, aelteste vorne
    QStringList m_wsprFunde;  // juengste WSPR-Zeilen (wspr_fund/wspr_slot), aelteste vorne
    QString     m_wsprStatus;
    std::function<QString()> m_ft8StatusQuelle;
    std::function<QString()> m_ft8AlsoQuelle;
    std::function<void(int)> m_ft8DurchgaengeZiel;
    std::function<std::pair<WorkedSummary, QString>(const QString&)> m_workedQuelle;
    std::function<std::pair<QString, QString>(const QString&)> m_qrzQuelle;
    std::function<QString(const QString&)> m_qrzFotoQuelle;
    std::function<QVector<QPair<QString, int>>()> m_uploadStandQuelle;
    std::function<void(const QString&, int)> m_bakenBefehl;
    QString m_bakenStand;
    std::function<void(const QString&)> m_eigenerLocatorZiel;
    std::function<QVector<KiwiStreifen>()> m_kiwiStreifenQuelle;
    std::function<QVector<SatelliteSight>()> m_satQuelle;
    std::function<QString(const QString&, const QString&, int)> m_kiwiStreifenZiel;
    std::function<QString(const QString&, const QStringList&)> m_kiwiZusatz;
    // 2026-12-12: log_profil (Hoehenprofil fuer die App) -- eine Abfrage
    // zur Zeit; die Antwort geht an den, der zuletzt gefragt hat.
    HoehenprofilAbfrage* profilAbfrage();
    void profilSenden(const QString& zeile);
    HoehenprofilAbfrage* m_profil{nullptr};
    QPointer<QWebSocket> m_profilFrager;
    QString m_kiwiTonId;
    qint64 m_kiwiTonMs{0};
    QHash<QString, qint64> m_kiwiLetzteZeileMs;   // Drossel je Profil
    QHash<QString, QPair<double, double>> m_kiwiBereich;   // letzter low/high je Profil
    QTimer* m_kiwiListeTimer{nullptr};
    // notch_ist:<tnf>,<id>:<hz>:<breite>:<an>|... (2026-12-12, App-Notch)
    QString notchIstZeile() const;
    QString bandstapelIstZeile() const;
    QString rxEqIstZeile() const;
    QString txEqIstZeile() const;
    void kiwiListeSenden(TciClientSession* nur);
    // log_export (2026-12-09): die zuletzt gebaute Exportdatei, damit das
    // Teil-fuer-Teil-Abholen sie nicht je Teil neu rechnet (60 s gueltig).
    QByteArray m_exportDaten;
    QString    m_exportArt;
    qint64     m_exportMs{0};
    int        m_exportKontakte{0};
    double m_rxMess[4]{0.0, 0.0, 0.0, 0.0};
    qint64 m_rxMessMs[4]{0, 0, 0, 0};   // 0 = nie gesetzt

    // Review P2 #5 follow-up (2026-05-22): guard flag for hookGlobalBroadcasts.
    // stop()'s QObject::disconnect(m_model, nullptr, this, nullptr) severs ALL
    // RadioModel -> this connections including the global broadcast subscribers,
    // so this flag is reset there and re-armed by hookGlobalBroadcasts on the
    // next start().  Idempotent: if already true, hookGlobalBroadcasts no-ops.
    bool m_globalBroadcastsWired{false};

    // TNF section 6.4: guard flag for the NotchModel master-enable broadcast
    // wired by hookSliceBroadcasts.  Deliberately NOT reset in stop(), unlike
    // m_globalBroadcastsWired above: stop()'s wholesale
    // QObject::disconnect(m_model, nullptr, this, nullptr) is rooted on
    // RadioModel, and NotchModel is a separate QObject, so that connection
    // survives a stop()/start() cycle intact.  hookSliceBroadcasts runs from
    // the constructor AND from every start(), so without this flag each
    // restart would add another subscriber and every flip would emit
    // duplicate rx_nf_enable frames.
    bool m_notchBroadcastWired{false};
    bool m_bandstapelBroadcastWired{false};

    // Phase 3J-1 review P2.3: guard flag for the IQ tap connection.
    // hookAudioAndIqTaps() sets this to true after connecting
    // RadioModel::rawIqData → onRawIqDataReceived; stop() resets it when it
    // disconnects the signal.  Prevents double-connect on repeated start() calls.
    bool m_iqTapConnected{false};

    // ── Phase 17: TX audio single-client mutex ───────────────────────────────
    //
    // Only ONE client may be the active TX audio source at a time.
    // Mirrors Thetis TCIServer.cs:7625-7651 [v2.10.3.13] —
    // TryAcquireActiveTxAudioListener / ReleaseActiveTxAudioListener.
    //
    // QPointer<QWebSocket> automatically nulls itself when the socket is
    // destroyed (on disconnect), so stale-pointer reads are safe:
    //   m_txAudioActiveClient.isNull()  →  client disconnected, mutex free.
    //
    // Access is main-thread only (onTextMessageReceived + onBinaryMessageReceived
    // both run on the Qt event loop that owns TciServer).  No additional locking.
    QPointer<QWebSocket> m_txAudioActiveClient;

    // ── Who keyed the radio (2026-09-17) ─────────────────────────────────────
    //
    // The client whose `trx:N,true` last keyed the radio, or null. Set in
    // onTextMessageReceived on `trx:N,true` (with or without the `tci`
    // suffix — WSJT-X keys without it), cleared on `trx:N,false` from that
    // client and whenever MOX starts going off from ANY source (moxChanging
    // with newMox=false in hookGlobalBroadcasts), so a later local key-up is never attributed
    // to a client. onClientDisconnected() unkeys the radio if the owner is
    // the socket that just vanished and MOX is still on — a client that
    // keyed and then crashed must not leave the transmitter keyed. The TX
    // audio mutex above is a different question (who may push audio) and
    // is tracked separately, as before.
    //
    // QPointer, main-thread only, same rules as m_txAudioActiveClient.
    QPointer<QWebSocket> m_moxOwner;

    // The one place MOX is released on the owner's behalf — from
    // onClientDisconnected() (socket gone) and from the watchdog (socket
    // alive, nobody answering). Clears the owner, unkeys if MOX is still
    // on, logs, emits moxReleasedOnClientLoss.
    void releaseMoxHeldBy(QWebSocket* ws, const QString& peer, const QString& why);
    // Sagt EINEM Client, dass sein Sendewunsch abgelehnt wurde und warum.
    // Begruendung an der Umsetzung: ein stummes Nein ist auf einer
    // Fernbedienung nicht von einem Fehler zu unterscheiden.
    void sendeAblehnung(const std::shared_ptr<TciClientSession>& session,
                        const QString& grund);

    // Band und Betriebsart der aktiven Scheibe, in ADIF-Schreibweise.
    // EINE Stelle: `log_qso:` traegt damit ein, `log_dup:` fragt damit
    // nach. Wuerden beide das selbst entscheiden, koennte die Dupe-Antwort
    // "schon gearbeitet" sagen und der Eintrag danach ein anderes Band
    // nennen -- und ADIF-Eigenheiten wie "LSB/USB sind Unterarten von SSB"
    // muessten an zwei Stellen stimmen.
    void bandUndModeDerScheibe(QString* band, QString* mode) const;

    void startKeyedWatchdog();
    void stopKeyedWatchdog();

    // Keyed-client watchdog state. The timer runs only while m_moxOwner is
    // set (started in the trx path, stopped in releaseMoxHeldBy / when the
    // owner is cleared). Pings carry the payload "Longpath-keyed" so the
    // ping test can tell them from the 20 s "Thetis" keepalive.
    QTimer* m_keyedWatchdog{nullptr};
    int     m_keyedWatchdogIntervalMs{1000};
    int     m_keyedWatchdogMaxUnanswered{3};
    int     m_ownerPingsUnanswered{0};

    // ── Sendezeit-Deckel (2026-09-30) ────────────────────────────────────────
    //
    // Der Wachhund darüber deckt zwei Fälle ab: Socket weg (Absturz) und
    // Socket lebt, aber niemand antwortet (Hänger). Er deckt NICHT den dritten
    // ab, der bei einer Handy-Fernbedienung der wahrscheinlichste ist: Client
    // lebt, antwortet brav auf jeden Ping — und sendet trotzdem weiter, weil
    // das Telefon in der Tasche liegt, die Sendetaste klemmt oder der Bediener
    // schlicht vergessen hat loszulassen. Gegen diesen Fall hilft nur eine
    // harte Obergrenze für die Dauer eines einzelnen Sendevorgangs.
    //
    // Das ist die klassische Zeitbegrenzung (time-out timer), die jedes
    // kommerzielle Funkgerät mitbringt; ON7OFF verlangt sie für seine
    // Fernbedienung ausdrücklich serverseitig (60-120 s empfohlen).
    //
    // Der Deckel läuft im gleichen Lebenszyklus wie der Wachhund: er startet,
    // wenn ein Client MOX erwirbt, und endet bei jeder Freigabe — damit greift
    // er ohne Zusatzarbeit auch bei Abbruch und Ping-Ausfall.
    //
    // Er gilt AUSSCHLIESSLICH für über TCI getastete Sendevorgänge. Ein am
    // Gerät selbst ausgelöstes MOX fasst er nicht an: wer vor dem Gerät sitzt,
    // sieht, dass er sendet, und braucht keinen Aufpasser.
    //
    // Einstellung `TciMaxTransmitSeconds` (AppSettings), 0 schaltet ihn ab.
    // Vorgabe 180 s: großzügig genug für einen langen Durchgang in Sprache,
    // kurz genug, dass ein vergessenes Mikrofon nicht das Band blockiert.
    void startTxTimeCap();
    void stopTxTimeCap();
    void onTxTimeCapExpired();

    QTimer* m_txTimeCap{nullptr};
    int     m_txTimeCapSeconds{180};

    // ── Phase 19: sensor broadcast timers ────────────────────────────────────
    //
    // From Thetis TCIServer.cs:2554-2581 [v2.10.3.13] — setRxSensorsEnabled /
    // setTxSensorsEnabled create System.Threading.Timer instances for their
    // respective callbacks.
    //
    // Longpath uses QTimers owned by TciServer (main-thread event loop).
    // Default interval 200 ms matches Thetis clsTCISensorManager._rxIntervalMs
    // / _txIntervalMs defaults (TCIServer.cs:491-492 [v2.10.3.13]).
    //
    // RX timer: always-on once start() is called; emits placeholder rx_sensors
    //   frames to subscribed clients (real readings wired in Phase 24+).
    // TX timer: always-on for Phase 19 stub; Phase 24+ gates on MOX state.
    // Siehe setTreatAllClientsAsRemoteForTest(). Ab Werk false; im laufenden
    // Programm wird das nie gesetzt.
    bool m_alleAlsNetzFuerTest{false};

    // ── Sperre gegen Durchprobieren (2026-10-01) ────────────────────────────
    //
    // Der Kopplungscode ist seit heute acht Zeichen lang statt 32, damit man
    // ihn auf einem Telefon abtippen kann. Was ihn schuetzt, ist deshalb
    // nicht mehr seine Laenge, sondern diese Sperre: wer ihn durchprobieren
    // will, darf es nicht oft genug.
    //
    // Die Zaehlung je Sitzung (authAttempts) genuegte dafuer nicht — nach
    // drei Fehlversuchen wird getrennt, und danach verbindet man eben neu.
    // Gezaehlt wird darum je GEGENSTELLE, und zwar ueber Verbindungen
    // hinweg.
    //
    // Adresse -> {Fehlversuche, Zeitpunkt des letzten}. Nach kMaxFehl ist
    // die Adresse fuer kSperreMs dicht; ein geglueckter Code loescht den
    // Eintrag sofort.
    // Abtastrate des I/Q-Stroms, vom Geraet gemeldet. Der Spektrum-Ausschnitt
    // rechnet damit, wie viele Hertz ein FFT-Bin abdeckt. Atomar, weil
    // onFftBinsReady aus der Ereignisschleife kommt und der Setter aus einem
    // Signal des Modells.
    std::atomic<int> m_fftSampleRate{0};

    QHash<QString, QPair<int, qint64>> m_fehlversuche;
    static constexpr int   kMaxFehl   = 8;
    static constexpr qint64 kSperreMs = 5 * 60 * 1000;

    // true, wenn die Gegenstelle gerade gesperrt ist.
    bool istGesperrt(const QString& peer) const;
    void merkeFehlversuch(const QString& peer);

    QTimer* m_rxSensorTimer{nullptr};
    QElapsedTimer m_paSensorZeit;      // pa_sensors: hoechstens einmal je Sekunde (2026-12-15)   // 200ms default; broadcasts rx_sensors to subscribed clients
    QTimer* m_txSensorTimer{nullptr};   // 200ms default; MOX-gated (Phase 24+ wires real gate)

    // ── Phase 3J-1 bench fix (2026-05-10): TX_CHRONO timing frames ───────────
    //
    // WSJT-X (and most TCI clients) only stream TX_AUDIO_STREAM binary frames
    // in response to TX_CHRONO (streamType=3) timing frames sent by the
    // server.  Without these, WSJT-X sits silent during a TX cycle even after
    // engaging PTT and acquiring the TX audio mutex — exactly the bench
    // symptom we hit.
    //
    // Ported from AetherSDR src/core/TciServer.cpp [verified working with
    // WSJT-X].  AetherSDR comment: "WSJT-X only sends TX audio in response to
    // TX_CHRONO (type=3) frames."  Also matches Thetis TCIServer.cs:5530-5533
    // [v2.10.3.13] — sendBinaryFrame(buildStreamPayload(..., TX_CHRONO, ...))
    // with Array.Empty<byte>() payload (header-only).
    //
    // Timing: 1024 stereo frames per period at 48 kHz == ~21.33 ms.  A fixed
    // 21 ms QTimer runs ~1.6% fast and warps digital-mode tones over a typical
    // FT8 12.6 s slot, so we poll more frequently (5 ms) and emit frames from
    // a monotonic elapsed-time accumulator — same approach as AetherSDR.
    //
    // m_txChronoTimer is created in start() and runs only while the TX audio
    // mutex is held (started on trx:N,true,tci; / stopped on trx:N,false; or
    // client disconnect).  m_txChronoClient mirrors m_txAudioActiveClient so
    // the timer slot can null-guard without re-reading the mutex pointer
    // (which can change mid-tick on a fast-reconnect).
    QTimer* m_txChronoTimer{nullptr};
    QPointer<QWebSocket> m_txChronoClient;
    QElapsedTimer m_txChronoClock;
    qint64 m_txChronoAccumNs{0};
    int m_txChronoTrx{0};

    // ── Phase 17: server-wide TX audio ring buffer ───────────────────────────
    //
    // Inbound TX binary frames from the active client are decoded and pushed
    // here by onBinaryMessageReceived (main thread).  TxChannel::feedTxAudioFromTci
    // drains this ring per audio-thread tick.
    //
    // Capacity 131072 bytes ≈ 16384 stereo float32 frames ≈ 341 ms at 48 kHz.
    // Matches the RX m_audioRing capacity so the same reasoning applies:
    // well above the drain headroom required against typical event-loop jitter.
    //
    // Phase 17 Longpath-original — Thetis keeps per-client m_txAudioQueue
    // (Queue<TCIQueuedTxAudio>) at TCIServer.cs:762-764 [v2.10.3.13].
    // Longpath uses a server-wide SPSC ring because only one client can
    // own the TX mutex at a time.
    AudioRingSpsc<131072> m_txAudioRing;
};

} // namespace Longpath

#endif // HAVE_WEBSOCKETS
