// =================================================================
// src/core/audio/PortAudioBus.h  (Longpath)
// =================================================================
//
// Phase 3O VAX cross-platform IAudioBus backend built on PortAudio
// v19.7.0. Longpath-original.
//
// Design spec: docs/architecture/2026-04-19-vax-design.md §3.2
// Plan:        docs/architecture/2026-04-19-phase3o-vax-plan.md (3.2–3.4)
//
// Supports both render (Output) and capture (Input) modes via
// PortAudioConfig::direction. Output: push() feeds the ring, the audio
// callback drains it to the device. Input: the audio callback captures
// from the device into the ring, pull() drains it. Host-API / device
// enumeration helpers are available statically (Task 3.3).
// =================================================================

#pragma once

#include "core/IAudioBus.h"

#include <atomic>
#include <memory>
#include <vector>

#include <QVector>

namespace Longpath { class Resampler; }

// Forward declarations so consumers of this header don't have to drag
// in <portaudio.h>. The concrete type is typedef'd the same way by
// PortAudio itself (`typedef void PaStream`).
typedef void PaStream;
struct PaDeviceInfo;
struct PaStreamCallbackTimeInfo;

namespace Longpath {

enum class AudioDirection { Output, Input };

struct PortAudioConfig {
    AudioDirection direction = AudioDirection::Output;  // Output = render; Input = capture
    int     hostApiIndex  = -1;     // -1 = PortAudio default
    // Name der gespeicherten Host-API ("Windows WASAPI", "CoreAudio", …).
    // AudioDeviceConfig legt die Wahl des Betreibers als Namen ab, nicht als
    // Index — der Index ist ein Laufzeitwert und zwischen zwei Starts nicht
    // stabil. resolveDevice() uebersetzt den Namen zurueck, sobald
    // hostApiIndex noch -1 ist. Leer = PortAudio-Vorgabe.
    QString driverApi;
    QString deviceName;             // empty = default
    // 128 frames @ 48 kHz = 2.67 ms per callback. On macOS this maps
    // to a CoreAudio HAL output latency of ~10-12 ms (CoreAudio
    // queues ~4 buffers).  Was 256 (22 ms PA latency); reduced to
    // shave ~11 ms off the end-to-end RX path now that the upstream
    // jitter (main-thread I/Q dispatch) has been fixed by Lever 2.
    // 128 is still well above any sensible Apple Silicon minimum and
    // doubles callback rate vs. 256, but Apple's audio I/O thread is
    // RT-prio and trivially handles this.  If a slower platform
    // shows stress here, the call site can override via setConfig().
    int     bufferSamples = 128;
    bool    exclusiveMode = false;  // WASAPI only
};

/// Heiszt dieses Aufnahmegeraet nach einem echten Mikrofon?
///
/// Die virtuellen Eingaenge (Teams, Zoom, BlackHole, Boom, DAX/VAX,
/// Splashtop …) sind zu viele und zu wechselhaft fuer eine Sperrliste;
/// stattdessen wird die Namenskonvention der Hardware erkannt. Steht
/// hier false, darf das Geraet nie ueber eine „Vorgabe" gewinnen: es
/// liefert mit grosser Wahrscheinlichkeit Stille, und eine Sendung aus
/// Stille sieht am Funkgeraet genauso aus wie eine richtige.
///
/// Die Namen kommen in der SPRACHE DES SYSTEMS — siehe die Markerliste
/// in PortAudioBus.cpp und den dort angeschriebenen Befund vom
/// 2026-10-29.
bool istHardwareMikrofonName(const QString& name);

class PortAudioBus : public IAudioBus {
public:
    PortAudioBus();
    ~PortAudioBus() override;

    // Call before open(). m_cfg is read on the main thread in open() only.
    void setConfig(const PortAudioConfig& cfg);

    struct HostApiInfo {
        int     index;
        QString name;
    };
    struct DeviceInfo {
        int     index;
        QString name;
        int     maxOutputChannels;
        int     maxInputChannels;
        int     defaultSampleRate;
        int     hostApiIndex;
    };

    // Enumeration helpers require Pa_Initialize() to have been called
    // (owned by the application lifecycle, not this class).
    static QVector<HostApiInfo> hostApis();
    static QVector<DeviceInfo>  outputDevicesFor(int hostApiIndex);
    static QVector<DeviceInfo>  inputDevicesFor(int hostApiIndex);

    bool open(const AudioFormat& format) override;
    void close() override;
    bool isOpen() const override { return m_stream != nullptr; }
    bool isAlive() const override;

    qint64 push(const char* data, qint64 bytes) override;
    qint64 pull(char* data, qint64 maxBytes) override;
    void   flush() override;

    float rxLevel() const override { return m_rxLevel.load(std::memory_order_acquire); }
    float txLevel() const override { return m_txLevel.load(std::memory_order_acquire); }

    QString     backendName() const override { return m_backendName; }
    AudioFormat negotiatedFormat() const override { return m_negFormat; }
    qint64 queuedFrames() const override;
    qint64 consumedFrames() const override;

    // Was ein Ausgabe-Rueckruf als Verbrauch meldet (consumedFrames), in
    // Floats: `gewollt` ist die Blocklaenge, die das Geraet abgeholt hat,
    // `ausDemRing` was davon aus dem Ring kam (samt uebersprungener Rahmen).
    // Oeffentlich und statisch, damit der Pruefstand des Driftausgleichs
    // dieselbe Regel faehrt wie der Rueckruf.
    //
    // Seit 2026-11-11 die volle Blocklaenge, wie Thetis: xrmatchOUT meldet
    // jeden Ruf mit `control (a, -(a->outsize))`, auch beim Leerlauf
    // (rmatch.c:464 [v2.10.3.15]). Der Verbrauch ist damit der Takt des
    // Geraets. Vorher zaehlte nur, was aus dem Ring kam; in Schueben
    // (Flex-Ton, laengste Pause 650 ms) mass die Vorsteuerung dann ihr
    // eigenes Verhaeltnis und lief weg, an der FLEX-8400 auf -8000 ppm.
    static constexpr qint64 verbrauchJeRueckruf(qint64 gewollt, qint64 ausDemRing)
    {
        (void)ausDemRing;
        return gewollt;
    }
    QString     errorString() const override { return m_err; }

    // Der gewuenschte Geraetename, wenn ein AUSGABE-Bus auf das Standardgeraet
    // ausgewichen ist, weil das gewaehlte nicht angesteckt war. Leer sonst.
    // AudioEngine meldet das dem Betreiber sichtbar (2026-12-06).
    QString     fallbackFrom() const { return m_fallbackFrom; }

    // Diagnostics: drop-oldest overrun accounting.  Output-mode push()
    // counts the event + samples lost every time the writer outruns the
    // reader by more than the ring's size.  paCallback then performs the
    // catch-up jump on its next entry.  Reset by clearDropStats().  Both
    // counters are loaded with relaxed semantics; they are observational
    // only and not safety-critical.
    quint32 ringOverrunEvents() const {
        return m_dropEvents.load(std::memory_order_relaxed);
    }
    quint64 ringOverrunSamples() const {
        return m_dropSamples.load(std::memory_order_relaxed);
    }
    quint32 ringUnderrunEvents() const {
        return m_underrunEvents.load(std::memory_order_relaxed);
    }
    /// PortAudios eigene Meldung: das Geraet des Betriebssystems lief
    /// leer, weil wir auf Host-API-Ebene zu spaet geliefert haben —
    /// unabhaengig davon, ob unser Ring gefuellt war. Der Kommentar an
    /// der Zaehlstelle in paCallback versprach diese Abfrage schon; bis
    /// 2026-09-04 gab es sie nicht.
    quint32 paOutputUnderflowEvents() const {
        return m_paOutputUnderflowEvents.load(std::memory_order_relaxed);
    }
    /// Gegenstueck: von uns geliefertes Material wurde verworfen.
    quint32 paOutputOverflowEvents() const {
        return m_paOutputOverflowEvents.load(std::memory_order_relaxed);
    }
    /// TX-Mikrofon-Klick-Untersuchung (2026-09-08): Nanosekunden
    /// (steady_clock) seit die Capture-Callback dieses Bus zuletzt
    /// wirklich lief, oder -1, wenn sie noch nie lief. Nur fuer
    /// Input-Buse aussagekraeftig. Damit laesst sich am Ort eines
    /// kurzen pull() unterscheiden: lief die Capture-Seite (CoreAudio-
    /// Thread) selbst gerade spaet, oder war sie puenktlich und der
    /// Abholer (radiogetakteter TX-Pump) kam ungewoehnlich frueh?
    qint64 nsSinceLastCaptureCallback() const;
    qint64 nsSinceLastCallback() const override { return nsSinceLastCaptureCallback(); }
    /// Capture frames discarded because a callback block exceeded the
    /// preallocated downmix scratch.  Expected to stay 0; non-zero
    /// means the host API is handing us blocks larger than the
    /// configured buffer size and the mic path is losing audio.
    quint64 downmixDroppedFrames() const {
        return m_downmixDroppedFrames.load(std::memory_order_relaxed);
    }
    void clearDropStats() {
        m_dropEvents.store(0, std::memory_order_relaxed);
        m_dropSamples.store(0, std::memory_order_relaxed);
        m_underrunEvents.store(0, std::memory_order_relaxed);
    }

    // ---- Capture-path helpers (pure; unit-tested directly) ----
    //
    // Both exist so the native-rate resampling path in paCallback is
    // testable without a physical device whose native rate differs
    // from the requested one.  Codex review, PR #291.

    /// Channel count we REPORT through negotiatedFormat() for a capture
    /// stream.  When the resampler is engaged the callback downmixes to
    /// mono before pushing to the ring, so the ring holds one float per
    /// output frame regardless of how many channels the device delivers.
    /// AudioEngine::pullTxMic() strides by negotiatedFormat().channels,
    /// so reporting the device's channel count here would make it read
    /// two samples per frame out of a mono ring -- half-rate, choppy
    /// TX audio.  Report mono whenever we are downmixing.
    static int reportedCaptureChannels(int streamChannels, bool resampling) {
        if (streamChannels < 1) { return 1; }
        return resampling ? 1 : streamChannels;
    }

    /// Average `channels` interleaved floats per frame down to mono.
    /// Writes at most `outCapacity` samples and returns the count
    /// written, so a caller in a real-time callback can never overrun
    /// its preallocated scratch.  channels <= 1 is a straight copy.
    static int downmixToMono(const float* interleaved, int frames,
                             int channels, float* out, int outCapacity);

private:
    PaStream*       m_stream{nullptr};
    PortAudioConfig m_cfg;
    AudioFormat     m_negFormat;
    QString         m_backendName;
    QString         m_err;
    QString         m_fallbackFrom;

    // macOS mic-input quality fix (2026-05-26):
    // When the device's native sample rate differs from the requested
    // 48 kHz, we open the PortAudio stream at the device's native rate
    // so CoreAudio's AUHAL sample-rate converter is bypassed entirely
    // (under load that converter delivers bursty / sub-rate samples,
    // which manifests as audible "digital jitter" on TX).  paCallback
    // then runs the captured native-rate frames through this r8brain
    // resampler before pushing to the ring.  Downstream consumers
    // continue to see the negotiated rate (m_negFormat.sampleRate),
    // not the actual hardware rate.  m_resampleScratch is sized for
    // the worst-case per-callback output count and reused between
    // callbacks (no per-call allocation).
    //
    // All four members below are read by paCallback on the PortAudio
    // audio thread, so open() must finish writing them BEFORE it calls
    // Pa_StartStream() -- the callback can fire the instant the stream
    // starts (Codex review, PR #291).
    int                                  m_nativeSampleRate{0};
    std::unique_ptr<Longpath::Resampler> m_inputResampler;
    std::vector<float>                   m_resampleScratch;

    // Actual channel count of the open capture stream.  Distinct from
    // m_negFormat.channels, which reports 1 while the resampler is
    // engaged because the callback downmixes before it hits the ring
    // (see reportedCaptureChannels above).  paCallback needs the real
    // stream layout to deinterleave.
    int                m_inputStreamChannels{0};

    // Preallocated downmix destination, sized from m_cfg.bufferSamples
    // in open().  Replaces a fixed 1024-float stack array that silently
    // discarded every frame past 1024 when the operator selected a
    // buffer size above that (the UI offers 2048).
    std::vector<float> m_monoScratch;

    // Frames the capture callback had to discard because they exceeded
    // m_monoScratch's capacity.  Should stay 0 -- PortAudio is opened
    // with a fixed framesPerBuffer -- but a host API that hands us a
    // larger block must be visible rather than silently truncating.
    std::atomic<quint64> m_downmixDroppedFrames{0};

    // Ring buffer for push/pull. SPSC, lock-free via std::atomic.
    // Output mode: push() (DSP thread) writes, audio callback reads.
    // Input mode:  audio callback writes, pull() (caller thread) reads.
    std::vector<float>  m_ring;
    std::atomic<qint64> m_ringRead{0};

    // ── Was WIRKLICH zum Geraet gegangen ist (2026-10-07) ────────────────
    //
    // `m_ringRead` taugt dafuer nicht: `flush()` setzt ihn auf den
    // Schreibzeiger, ohne dass das Geraet eine einzige dieser Rahmen
    // gehoert haette. Wer daraus den Verbrauch liest, bekommt beim
    // Stummschalten einen Sprung geschenkt.
    //
    // Dieser Zaehler waechst NUR im Rueckruf und nur um das, was dort
    // wirklich aus dem Ring geholt wurde. Unterlaeuft der Ring, holt der
    // Rueckruf nichts und der Zaehler steht -- richtig so, denn gehoert
    // hat das Geraet dann auch nichts.
    std::atomic<qint64> m_verbrauchteFloats{0};
    std::atomic<qint64> m_ringWrite{0};

    std::atomic<float> m_rxLevel{0.0f};
    std::atomic<float> m_txLevel{0.0f};

    // Drop-oldest accounting (see ringOverrunEvents above).  Producer-only
    // writers (push() on the DSP thread); observers read.
    std::atomic<quint32> m_dropEvents{0};
    std::atomic<quint64> m_dropSamples{0};

    // Underrun accounting: paCallback increments on the leading edge of
    // every silence run (ring empty when audio device asked for samples).
    // Counts distinct events, not silent frames.  Bench diagnostic for
    // the audio jitter / crackle hunt.
    std::atomic<quint32> m_underrunEvents{0};

    // PortAudio backend-reported anomalies via the callback's flags
    // parameter.  paOutputUnderflow = the OS audio device ran out of
    // samples; paOutputOverflow = data we supplied was discarded.
    // Distinct from m_underrunEvents (our ring-side check) — these
    // come from the OS/CoreAudio layer regardless of what our ring
    // looks like.
    std::atomic<quint32> m_paOutputUnderflowEvents{0};
    std::atomic<quint32> m_paOutputOverflowEvents{0};

    // Wall-clock (steady_clock, ns since epoch) of the most recent
    // Input-direction callback invocation. Written by paCallback on
    // the audio thread every time it runs (success or not); read from
    // any thread via nsSinceLastCaptureCallback(). 0 = never ran.
    std::atomic<qint64> m_lastCaptureCallbackNs{0};

    // Crossfade state for discontinuity smoothing in paCallback.  Only
    // read / written from the audio callback (single-threaded by
    // PortAudio contract), so plain non-atomic floats are safe.
    // m_lastOutL / m_lastOutR hold the last sample emitted to each
    // channel; the crossfade ramps from those values up to the next
    // ring sample over kCrossfadeFrames stereo frames whenever a
    // drop-oldest catch-up OR an underrun-to-resume transition is
    // detected.
    static constexpr int kCrossfadeFrames = 128;  // ~2.7 ms at 48 kHz
    float m_lastOutL{0.0f};
    float m_lastOutR{0.0f};
    int   m_crossfadeFramesRem{0};

    static int paCallback(const void* in, void* out,
                          unsigned long frames,
                          const PaStreamCallbackTimeInfo* timeInfo,
                          unsigned long flags,
                          void* userData);
};

} // namespace Longpath
