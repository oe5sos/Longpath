// =================================================================
// tests/tst_master_mixer.cpp  (Longpath)
// =================================================================
// no-port-check: Longpath-original test infrastructure. The Thetis
// aamix.c citations below are rationale, not ported code: they record
// WHY the barrier waits without a timeout and why a slice leaves the mix
// only when told to, so that a future reader does not reintroduce the
// stall-demotion heuristic these tests exist to prevent. The ported
// logic itself lives in src/core/audio/MasterMixer.{h,cpp}, which carry
// the verbatim Warren Pratt NR0V header and the PROVENANCE rows.
// =================================================================

#include <QtTest/QtTest>
#include <QSemaphore>
#include "core/audio/MasterMixer.h"
#include <array>
#include <atomic>
#include <thread>
#include <vector>
#include <cmath>

using namespace Longpath;

// Phase 3F reworked MasterMixer from "accumulate then unconditionally
// flush" into per-slice rings behind a readiness barrier, so N slices
// produce ONE mixed block per audio period rather than N pushes.
//
// The gain/pan/mute cases below set the ramp to a single frame so they
// keep asserting steady-state values. The ramp itself is covered
// separately at the bottom; it is 240 frames (5 ms) in production, which
// is what stops a slice joining or leaving from clicking.
namespace {
// Zwei Kiwis ohne Funkgeraet, mit gestellter Uhr: je 43 ms ein Block. Der
// erste (Nummer 0) liefert Stille, damit am Ausgang nur der zweite zu hoeren
// ist.
struct TwoKiwis {
    static constexpr int kBlock = 2048;
    static constexpr std::int64_t kStepNs = 42666667;
    MasterMixer mix;
    std::int64_t now{1000000000};
    std::vector<float> first = std::vector<float>(2 * kBlock, 0.0f);
    std::vector<float> second = std::vector<float>(2 * kBlock, 0.25f);
    std::vector<float> out = std::vector<float>(2 * kBlock, 0.0f);
    std::int64_t lastHeard{1000000000};
    int longestGapMs{0};
    int produced{0};

    TwoKiwis() {
        mix.setRampFrames(1);
        mix.setClockForTest([this] { return now; });
        for (int id = 0; id < 2; ++id) {
            mix.setSliceGain(id, 1.0f, 0.0f);
            mix.setSliceOpportunistic(id, true);
            mix.setSliceCushion(id, 8192, 57600);
        }
    }
    void feed(int id, const std::vector<float>& block) {
        mix.accumulate(id, block.data(), kBlock);
        const int n = mix.tryDrain(out.data(), kBlock);
        produced += n;
        if (n > 0 && out[2 * (n - 1)] > 0.1f) { lastHeard = now; }
    }
    void run(int ms, bool firstDelivers) {
        const std::int64_t end = now + std::int64_t(ms) * 1000000;
        while (now < end) {
            now += kStepNs;
            if (firstDelivers) { feed(0, first); }
            feed(1, second);
            longestGapMs = std::max(longestGapMs,
                                    int((now - lastHeard) / 1000000));
        }
    }
    void burstFromFirst(int blocks) {
        for (int i = 0; i < blocks; ++i) { feed(0, first); }
    }
    void resetGap() { longestGapMs = 0; lastHeard = now; }
};
} // namespace

class TstMasterMixer : public QObject {
    Q_OBJECT
private slots:
    void emptyMixDrainsNothing() {
        MasterMixer mix;
        std::array<float, 16> out{};
        // Nothing queued, so nothing leaves. Returning 0 (rather than a
        // block of silence) is what keeps the caller from pushing.
        QCOMPARE(mix.tryDrain(out.data(), 8), 0);
    }

    void singleSliceUnityGainMixesThrough() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(42, 1.0f, 0.0f);  // unity, center
        std::array<float, 4> in = {0.5f, 0.5f, -0.25f, -0.25f};  // 2 frames stereo
        mix.accumulate(42, in.data(), 2);
        std::array<float, 4> out{};
        QCOMPARE(mix.tryDrain(out.data(), 2), 2);
        QCOMPARE(out[0], 0.5f);
        QCOMPARE(out[1], 0.5f);
        QCOMPARE(out[2], -0.25f);
        QCOMPARE(out[3], -0.25f);
    }

    // The single-slice path must still drain inside the same call that
    // fed it: that is the guarantee that one slice sees no added latency.
    void aLoneSliceDrainsImmediately() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(0, 1.0f, 0.0f);
        std::array<float, 2> in = {0.5f, 0.5f};
        mix.accumulate(0, in.data(), 1);
        std::array<float, 2> out{};
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
    }

    void twoSlicesSumLinearly() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(1, 1.0f, 0.0f);
        mix.setSliceGain(2, 1.0f, 0.0f);
        std::array<float, 2> a = {0.3f, 0.3f};
        std::array<float, 2> b = {0.4f, 0.4f};
        mix.accumulate(1, a.data(), 1);
        mix.accumulate(2, b.data(), 1);
        std::array<float, 2> out{};
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(out[0], 0.7f);
        QCOMPARE(out[1], 0.7f);
    }

    // ── The barrier, and the bench defect it fixes ────────────────────
    //
    // Two slices feeding the mix must produce ONE drained block, not two.
    // Before the rework each slice's block was flushed and pushed on its
    // own, handing the sink twice the audio it could consume.
    void oneSliceShortOfTheBarrierDrainsNothing() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(1, 1.0f, 0.0f);
        mix.setSliceGain(2, 1.0f, 0.0f);
        std::array<float, 2> blk = {0.5f, 0.5f};
        std::array<float, 2> out{};

        // Both enrol, both deliver, one block out.
        mix.accumulate(1, blk.data(), 1);
        mix.accumulate(2, blk.data(), 1);
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(mix.producingSliceCount(), 2);

        // Now only slice 1 delivers. Slice 2 is still a member, so the
        // barrier holds and nothing is pushed this period.
        mix.accumulate(1, blk.data(), 1);
        QCOMPARE(mix.tryDrain(out.data(), 1), 0);
    }

    // Two DDCs deliver in clumps, not alternating. A burst from one slice
    // must never evict the other: the slice is late, not gone.
    //
    // This is the 2026-07-27 ANAN-G2E bench defect ("scratchy and robo
    // digitized as soon as the second pan is up, clears when it is
    // removed"). The old 2-block stall demotion mistook a clumped-but-live
    // slice for a dead one, emitted blocks carrying one receiver instead of
    // the sum, and pushed more blocks than periods had elapsed.
    //
    // Upstream has no such rule to port: mix_main blocks on
    // WaitForMultipleObjects(nactive, Aready, TRUE, INFINITE) with no
    // timeout at all, and a stream leaves the mix only through an explicit
    // SetAAudioMixState. From Thetis aamix.c:43 and aamix.c:522
    // [v2.10.3.15].
    void aBurstFromOneSliceNeverEvictsTheOther() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(1, 1.0f, 0.0f);
        mix.setSliceGain(2, 1.0f, 0.0f);
        std::array<float, 2> a = {0.3f, 0.3f};
        std::array<float, 2> b = {0.4f, 0.4f};
        std::array<float, 2> out{};

        // Both deliver, so both are members.
        mix.accumulate(1, a.data(), 1);
        mix.accumulate(2, b.data(), 1);
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(mix.producingSliceCount(), 2);

        // Slice 1 bursts three blocks with nothing from slice 2 in flight.
        // The barrier must hold every time: no block may leave without 2.
        for (int i = 0; i < 3; ++i) {
            mix.accumulate(1, a.data(), 1);
            QCOMPARE(mix.tryDrain(out.data(), 1), 0);
        }
        QCOMPARE(mix.producingSliceCount(), 2);  // nobody evicted

        // Slice 2's clump arrives. Every block that leaves carries BOTH,
        // and the backlog drains one block per period, not all at once.
        for (int i = 0; i < 3; ++i) {
            mix.accumulate(2, b.data(), 1);
            QCOMPARE(mix.tryDrain(out.data(), 1), 1);
            QCOMPARE(out[0], 0.7f);
        }
    }

    // What replaces stall demotion. A member that stops delivering holds
    // the barrier for as long as it stays a member: the mixer cannot tell
    // "late" from "gone", so the slice lifecycle tells it instead.
    //
    // From Thetis aamix.c:522 [v2.10.3.15], SetAAudioMixState is the only
    // way a stream leaves the mix: it stops the mixer, clears the stream's
    // bit in a->active, drops it from the Aready wait set, resets its
    // accept[] gate, and restarts. Nothing times out.
    void aSliceHoldsTheBarrierUntilExplicitlyWithdrawn() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(1, 1.0f, 0.0f);
        mix.setSliceGain(2, 1.0f, 0.0f);
        std::array<float, 2> blk = {0.5f, 0.5f};
        std::array<float, 2> out{};

        mix.accumulate(1, blk.data(), 1);
        mix.accumulate(2, blk.data(), 1);
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(mix.producingSliceCount(), 2);

        // Slice 2 goes quiet. No elapsed number of periods rescues this:
        // while slice 2 is still a member the barrier holds, every time.
        for (int i = 0; i < 50; ++i) {
            mix.accumulate(1, blk.data(), 1);
            QCOMPARE(mix.tryDrain(out.data(), 1), 0);
        }
        QCOMPARE(mix.producingSliceCount(), 2);

        // The slice lifecycle withdraws it, and the mix flows again with
        // slice 1 alone.
        mix.setSliceStreaming(2, false);
        QCOMPARE(mix.producingSliceCount(), 1);
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(out[0], 0.5f);

        // It rejoins once the lifecycle re-admits it and it delivers.
        mix.setSliceStreaming(2, true);
        mix.accumulate(2, blk.data(), 1);
        QCOMPARE(mix.producingSliceCount(), 2);
    }

    // Withdrawing a slice must not strand what it already queued, and must
    // not let a withdrawn slice keep contributing audio.
    void aWithdrawnSliceStopsContributing() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(1, 1.0f, 0.0f);
        mix.setSliceGain(2, 1.0f, 0.0f);
        std::array<float, 2> a = {0.3f, 0.3f};
        std::array<float, 2> b = {0.4f, 0.4f};
        std::array<float, 2> out{};

        mix.accumulate(1, a.data(), 1);
        mix.accumulate(2, b.data(), 1);
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(out[0], 0.7f);

        // Slice 2 is withdrawn while slice 1 keeps running. Output is
        // slice 1 alone from here on.
        mix.setSliceStreaming(2, false);
        mix.accumulate(1, a.data(), 1);
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(out[0], 0.3f);
    }

    void withdrawal_invalidates_queued_audio_before_readmission() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSlewUpFrames(0);
        mix.setSliceGain(1, 1.0f, 0.0f);
        mix.setSliceGain(2, 1.0f, 0.0f);

        const std::array<float, 2> old = {0.4f, 0.4f};
        const std::array<float, 2> solo = {0.3f, 0.3f};
        const std::array<float, 2> fresh = {0.2f, 0.2f};
        std::array<float, 2> out{};

        // Slice 2 gets one block ahead. Draining the synchronized first
        // pair leaves one old 0.4 block queued only on slice 2.
        mix.accumulate(2, old.data(), 1);
        mix.accumulate(2, old.data(), 1);
        mix.accumulate(1, old.data(), 1);
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(out[0], 0.8f);

        // Withdrawal removes slice 2 from the barrier and invalidates its
        // queued generation. Slice 1 must drain alone: the stale 0.4 must
        // not turn this into 0.7.
        mix.setSliceStreaming(2, false);
        mix.accumulate(1, solo.data(), 1);
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(out[0], 0.3f);
        QCOMPARE(out[1], 0.3f);

        // Re-admission does not make the old generation valid again. Slice
        // 2 contributes only after its fresh 0.2 block arrives.
        mix.setSliceStreaming(2, true);
        mix.accumulate(2, fresh.data(), 1);
        mix.accumulate(1, fresh.data(), 1);
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(out[0], 0.4f);
        QCOMPARE(out[1], 0.4f);
    }

    void withdrawalDuringAdmittedDrainInvalidatesTheResult() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSlewUpFrames(0);
        mix.setSliceGain(1, 1.0f, 0.0f);
        const std::array<float, 2> old = {0.7f, 0.7f};
        std::array<float, 2> out{};
        mix.accumulate(1, old.data(), 1);

        QSemaphore admitted;
        QSemaphore resume;
        mix.setDrainAdmissionHookForTest([&] {
            admitted.release();
            resume.acquire();
        });

        std::atomic<int> drained{-1};
        std::thread audio([&] {
            drained.store(mix.tryDrain(out.data(), 1),
                          std::memory_order_release);
        });

        const bool admissionObserved = admitted.tryAcquire(1, 1000);
        if (admissionObserved) {
            mix.setSliceStreaming(1, false);
        }
        resume.release();
        audio.join();

        QVERIFY2(admissionObserved, "drain never reached the admission seam");
        QCOMPARE(drained.load(std::memory_order_acquire), 0);
    }

    // The TX monitor feeds only during MOX. If it enrolled as a barrier
    // member it would stall the drain for kStallTolerance periods every
    // time TX stopped, so it is marked opportunistic and mixed in only
    // when it happens to have audio.
    void anOpportunisticSlotNeverHoldsUpTheDrain() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(1, 1.0f, 0.0f);
        mix.setSliceGain(-2, 1.0f, 0.0f);
        mix.setSliceOpportunistic(-2, true);
        std::array<float, 2> blk = {0.5f, 0.5f};
        std::array<float, 2> out{};

        // ── Phase A: one block is not enough to be heard any more ────
        //
        // 2026-08-11 prime gate: with a barrier member pacing the
        // drain, an opportunistic slot stays SILENT until it has
        // buffered one drain block plus kOpportunisticPrimeMarginFrames
        // (256) of slack — the fix for the light periodic scratch of a
        // slot that ran dry mid-block. It still must not hold up the
        // drain while it buffers.
        mix.accumulate(1, blk.data(), 1);
        mix.accumulate(-2, blk.data(), 1);
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(out[0], 0.5f);                  // member only — buffering
        QCOMPARE(mix.producingSliceCount(), 1);  // only slice 1 enrolled

        // ── Phase B: primed → summed in ──────────────────────────────
        // 257 more frames: avail (258) >= n (1) + margin (256).
        std::vector<float> primeBlk(2 * 257, 0.5f);
        mix.accumulate(-2, primeBlk.data(), 257);
        mix.accumulate(1, blk.data(), 1);
        out = {};
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(out[0], 1.0f);

        // ── Phase C: producer stops → plays out, then de-primes ──────
        //
        // The moment TX ends the slot stops feeding. It keeps playing
        // its buffered tail (257 frames left) — but a drain LARGER than
        // the tail must not stop the waveform mid-block: the slot
        // de-primes, drops the residue, and goes silent for the whole
        // block. The drain itself is never held up.
        std::vector<float> memberBlk(2 * 258, 0.5f);
        std::vector<float> bigOut(2 * 258, 0.0f);
        mix.accumulate(1, memberBlk.data(), 258);
        QCOMPARE(mix.tryDrain(bigOut.data(), 258), 258);
        QCOMPARE(bigOut[0], 0.5f);               // member only, first frame…
        QCOMPARE(bigOut[2 * 257], 0.5f);         // …and last frame alike

        // ── Phase D: a single fresh block stays silent again ─────────
        // De-primed means re-buffering from scratch, not chattering.
        mix.accumulate(-2, blk.data(), 1);
        mix.accumulate(1, blk.data(), 1);
        out = {};
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(out[0], 0.5f);
    }

    // Internet-Ton (KiwiSDR) kommt in Schueben: mit grossem Startpolster bleibt die
    // Scheibe still, bis genug gepuffert ist, und ueberbrueckt dann eine Luecke.
    void aLargeCushionBridgesABurstGap() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(1, 1.0f, 0.0f);
        mix.setSliceGain(-2, 1.0f, 0.0f);
        mix.setSliceOpportunistic(-2, true);
        mix.setSliceCushion(-2, 4000, 8000);
        std::array<float, 2> blk = {0.5f, 0.5f};
        std::array<float, 2> out{};
        mix.accumulate(1, blk.data(), 1);
        mix.accumulate(-2, blk.data(), 1);
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(out[0], 0.5f);                  // noch still: erst das Polster fuellen

        std::vector<float> burst(2 * 4100, 0.5f);   // ein Schub von 4100 Frames
        mix.accumulate(-2, burst.data(), 4100);
        mix.accumulate(1, blk.data(), 1);
        out = {};
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(out[0], 1.0f);                  // jetzt hoerbar

        // Luecke: 100 weitere Zuege ohne neuen Schub -- der Vorrat traegt.
        for (int i = 0; i < 100; ++i) {
            mix.accumulate(1, blk.data(), 1);
            out = {};
            QCOMPARE(mix.tryDrain(out.data(), 1), 1);
            QCOMPARE(out[0], 1.0f);
        }
    }

    // 2026-11-28: eine gewollte Pause (Sendesperre) darf den Verzug nicht
    // verdoppeln. Ohne restartSliceCushion() braeuchte die Scheibe nach dem
    // Leerlaufen 1025 Frames, bevor wieder etwas zu hoeren ist.
    void aDeliberatePauseDoesNotGrowTheCushion() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(1, 1.0f, 0.0f);
        mix.setSliceGain(-2, 1.0f, 0.0f);
        mix.setSliceOpportunistic(-2, true);
        mix.setSliceCushion(-2, 512, 8192);
        std::array<float, 2> blk = {0.5f, 0.5f};
        std::array<float, 2> out{};

        std::vector<float> first(2 * 520, 0.5f);
        mix.accumulate(1, blk.data(), 1);
        mix.accumulate(-2, first.data(), 520);
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(out[0], 1.0f);

        // Pause: nichts mehr geliefert, bis die Scheibe leer ist.
        for (int i = 0; i < 530; ++i) {
            mix.accumulate(1, blk.data(), 1);
            QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        }
        QCOMPARE(out[0], 0.5f);

        mix.restartSliceCushion(-2);
        std::vector<float> again(2 * 520, 0.5f);
        mix.accumulate(-2, again.data(), 520);
        mix.accumulate(1, blk.data(), 1);
        out = {};
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(out[0], 1.0f);
    }

    // Flex + Kiwi (2026-11-25, Betreiber: "sobald ich Kiwi hoere, schlecht").
    // Beide Quellen laufen "nebenher" (keine Taktquelle). Frueher gab jeder
    // Zug so viele Frames aus wie die VOLLSTE Quelle: die kontinuierliche
    // (Flex, ohne Polster) wurde dann mit Stille aufgefuellt und zerhackt.
    void kiwiNebenDemFlexZerhacktIhnNicht() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(0, 1.0f, 0.0f);
        mix.setSliceGain(1, 1.0f, 0.0f);
        mix.setSliceOpportunistic(0, true);        // Flex
        mix.setSliceOpportunistic(1, true);        // Kiwi
        mix.setSliceCushion(1, 4096, 32768);
        std::vector<float> flex(2 * 480, 0.25f);   // 10 ms je Paket
        std::vector<float> kiwi(2 * 2048, 0.25f);  // 43 ms je Paket
        std::vector<float> out(2 * 8192, 0.0f);
        int flexOut = 0, produced = 0, holes = 0;
        for (int i = 0; i < 400; ++i) {
            // Anlauf nicht zaehlen: da ist erst eine Quelle da.
            if (i == 40) { produced = 0; flexOut = 0; }
            if (i % 4 == 0) {                       // der Kiwi in Schueben
                mix.accumulate(1, kiwi.data(), 2048);
                const int n = mix.tryDrain(out.data(), 8192);
                for (int f = 0; f < n; ++f) { if (i > 40 && out[2 * f] < 0.2f) { ++holes; } }
                produced += n;
            }
            mix.accumulate(0, flex.data(), 480);
            const int n = mix.tryDrain(out.data(), 8192);
            for (int f = 0; f < n; ++f) { if (i > 40 && out[2 * f] < 0.2f) { ++holes; } }
            produced += n;
            flexOut += 480;
        }
        // Takt = Flex: es kommt genauso viel heraus wie der Flex liefert ...
        QVERIFY2(std::abs(produced - flexOut) <= 960,
                 qPrintable(QStringLiteral("aus %1, Flex %2").arg(produced).arg(flexOut)));
        // ... und der Flex hat keine Loecher.
        QCOMPARE(holes, 0);
    }

    // 2026-11-28: ohne Funkgeraet gibt ein Kiwi den Takt vor. Stockt er,
    // standen alle still, bis er 24 Zuege lang nichts geliefert hatte --
    // mit zwei Kiwis rund eine Sekunde.
    void aStallingPacerHandsOverQuickly() {
        TwoKiwis k;
        k.run(2000, true);                       // beide laufen sich ein
        k.resetGap();
        k.run(2000, false);                      // der erste liefert nichts mehr
        QVERIFY2(k.longestGapMs <= 300,
                 qPrintable(QStringLiteral("Stille %1 ms").arg(k.longestGapMs)));
        // Der andere laeuft in Echtzeit weiter, nicht doppelt und nicht halb.
        k.resetGap();
        const int before = k.produced;
        k.run(2000, false);
        QVERIFY(std::abs((k.produced - before) - 2000 * 48) <= 2 * TwoKiwis::kBlock);
    }

    // Ein Kiwi, der nur noch in Schueben kommt, darf den Takt nicht
    // zurueckholen: sonst reisst bei jeder Pause auch der andere ab.
    void aPacerThatOnlyBurstsDoesNotTakeTheMixBack() {
        TwoKiwis k;
        k.run(2000, true);
        k.run(1000, false);
        k.resetGap();
        for (int i = 0; i < 20; ++i) {
            k.run(300, false);
            k.burstFromFirst(7);                 // das Versaeumte auf einmal
        }
        QVERIFY2(k.longestGapMs <= 100,
                 qPrintable(QStringLiteral("Stille %1 ms").arg(k.longestGapMs)));
    }

    // Kommt er wieder ordentlich, bleibt der Takt, wo er ist -- der Wechsel
    // zurueck haette den zweiten erneut puffern lassen.
    void aRecoveredSourceDoesNotInterruptTheNewPacer() {
        TwoKiwis k;
        k.run(2000, true);
        k.run(2000, false);
        k.resetGap();
        const int before = k.produced;
        k.run(5000, true);
        QVERIFY2(k.longestGapMs <= 100,
                 qPrintable(QStringLiteral("Stille %1 ms").arg(k.longestGapMs)));
        QVERIFY(std::abs((k.produced - before) - 5000 * 48) <= 2 * TwoKiwis::kBlock);
    }

    // ── Master slew across a membership change ────────────────────────
    //
    // Re-admitting a slice must fade the MIXED output in, not resume it at
    // full amplitude in one sample. That abrupt resume is the "kerplunk at
    // the end of the unkey" reported on the 2026-07-27 G2E bench: MOX
    // withdraws the TX slice, and on unkey its audio came back instantly.
    //
    // Thetis fades. create_aaslew builds a raised-cosine window
    //   cup[i] = 0.5 * (1.0 - cos (theta)),  theta over [0, PI]
    // (aamix.c:86-92 [v2.10.3.15]), and open_mixer sets the upslew flag and
    // blocks until it completes (aamix.c:494-505) on every membership
    // change made through SetAAudioMixState (aamix.c:522).
    //
    // The RX mixer asks for 10 ms of it: create_aamix is called with
    // tdelayup 0.000 / tslewup 0.010 / tdelaydown 0.000 / tslewdown 0.010
    // (cmaster.c:297-313 [v2.10.3.15]). Note the VAC mixer passes 0.0 for
    // all four (ivac.c:106), so only the RX path slews.
    //
    // Ramp collapsed to one frame so this isolates the master slew from the
    // per-slice anti-click ramp.
    void readmittingASliceFadesTheMixIn() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(1, 1.0f, 0.0f);

        std::array<float, 8> in = {1.0f, 1.0f, 1.0f, 1.0f,
                                   1.0f, 1.0f, 1.0f, 1.0f};  // 4 frames
        std::array<float, 8> out{};

        // Withdraw and re-admit, exactly as a MOX cycle does.
        mix.setSliceStreaming(1, false);
        mix.setSliceStreaming(1, true);

        mix.accumulate(1, in.data(), 4);
        QCOMPARE(mix.tryDrain(out.data(), 4), 4);

        // First frame must be far below unity, and the output rising.
        QVERIFY2(out[0] < 0.05f,
                 qPrintable(QString("first frame %1 should be near silence")
                                .arg(static_cast<double>(out[0]))));
        QVERIFY(out[2] > out[0]);
        QVERIFY(out[4] > out[2]);
        QVERIFY(out[6] > out[4]);
    }

    // Once the slew has run its course the mix sits at unity, so a steady
    // stream is not permanently attenuated.
    void theMixReachesUnityAfterTheSlew() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(1, 1.0f, 0.0f);
        mix.setSliceStreaming(1, true);

        // 10 ms at 48 kHz is 480 frames; run well past it.
        std::vector<float> in(2048 * 2, 1.0f);
        std::vector<float> out(2048 * 2, 0.0f);
        for (int rep = 0; rep < 4; ++rep) {
            mix.accumulate(1, in.data(), 512);
            mix.tryDrain(out.data(), 512);
        }
        // Tail of the last block is past the slew and must be unity.
        QVERIFY(std::abs(out[1022] - 1.0f) < 0.0001f);
    }

    // The anti-VOX mixer must NOT slew. Thetis creates the RX mixer with
    // tslewup 0.010 but the anti-VOX mixer with 0.000 on all four slew
    // parameters (cmaster.c:297-313 vs cmaster.c:159-175 [v2.10.3.15]).
    // The DEXP reference has to be amplitude-faithful from the first sample
    // after a transition, so the slew length is per instance.
    void slewCanBeDisabledPerInstance() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSlewUpFrames(0);
        mix.setSliceGain(1, 1.0f, 0.0f);

        std::array<float, 8> in = {1.0f, 1.0f, 1.0f, 1.0f,
                                   1.0f, 1.0f, 1.0f, 1.0f};
        std::array<float, 8> out{};

        // Arming would normally fade the mix in over kSlewUpFrames.
        mix.setSliceStreaming(1, false);
        mix.setSliceStreaming(1, true);

        mix.accumulate(1, in.data(), 4);
        QCOMPARE(mix.tryDrain(out.data(), 4), 4);

        // With slew disabled the first frame is already at full amplitude.
        QVERIFY(std::abs(out[0] - 1.0f) < 0.0001f);
    }

    void panFullLeftSuppressesRight() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(1, 1.0f, -1.0f);  // full left
        std::array<float, 2> in = {0.5f, 0.5f};
        mix.accumulate(1, in.data(), 1);
        std::array<float, 2> out{};
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QVERIFY(out[0] > 0.4f);
        QVERIFY(std::abs(out[1]) < 0.0001f);
    }

    void muteZerosContribution() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(1, 1.0f, 0.0f);
        std::array<float, 2> in = {0.9f, 0.9f};
        // Mute now rides in with the block: the audio thread must not
        // take the slice-map mutex that setSliceMuted() holds.
        mix.accumulate(1, in.data(), 1, /*muted*/ true);
        std::array<float, 2> out{};
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        QCOMPARE(out[0], 0.0f);
        QCOMPARE(out[1], 0.0f);
    }

    void unknownSliceIsIgnored() {
        MasterMixer mix;
        std::array<float, 2> in = {0.9f, 0.9f};
        mix.accumulate(999, in.data(), 1);  // never registered
        std::array<float, 2> out{};
        QCOMPARE(mix.tryDrain(out.data(), 1), 0);
    }

    void drainConsumesWhatItTook() {
        MasterMixer mix;
        mix.setRampFrames(1);
        mix.setSliceGain(1, 1.0f, 0.0f);
        std::array<float, 2> in = {0.5f, 0.5f};
        mix.accumulate(1, in.data(), 1);
        std::array<float, 2> out{};
        QCOMPARE(mix.tryDrain(out.data(), 1), 1);
        // The ring is empty now, so the next drain has nothing to give.
        std::array<float, 2> out2{};
        QCOMPARE(mix.tryDrain(out2.data(), 1), 0);
    }

    void removedSliceNoLongerMixes() {
        MasterMixer mix;
        mix.setSliceGain(1, 1.0f, 0.0f);
        mix.removeSlice(1);
        std::array<float, 2> in = {0.9f, 0.9f};
        mix.accumulate(1, in.data(), 1);
        std::array<float, 2> out{};
        QCOMPARE(mix.tryDrain(out.data(), 1), 0);
    }

    // ── Anti-click ────────────────────────────────────────────────────
    //
    // A slice's first block fades in over the ramp instead of stepping
    // to full gain, which is what stops a pan or slice appearing from
    // clicking. Per-slice gain ramp rather than a port of Thetis's
    // upslew/downslew, which gates the mixed output and is built for VAC
    // stream start/stop; see MasterMixer.h.
    void aJoiningSliceFadesInRatherThanStepping() {
        MasterMixer mix;
        mix.setRampFrames(4);
        mix.setSliceGain(1, 1.0f, 0.0f);
        std::array<float, 8> in = {1.0f, 1.0f, 1.0f, 1.0f,
                                   1.0f, 1.0f, 1.0f, 1.0f};  // 4 frames
        mix.accumulate(1, in.data(), 4);
        std::array<float, 8> out{};
        QCOMPARE(mix.tryDrain(out.data(), 4), 4);

        // Strictly rising, starting well below unity and reaching it.
        QVERIFY(out[0] < 0.3f);
        QVERIFY(out[2] > out[0]);
        QVERIFY(out[4] > out[2]);
        QVERIFY(out[6] > out[4]);
        QVERIFY(std::abs(out[6] - 1.0f) < 0.0001f);
    }

    void aMutedSliceFadesOutRatherThanCutting() {
        MasterMixer mix;
        mix.setRampFrames(4);
        mix.setSliceGain(1, 1.0f, 0.0f);
        std::array<float, 8> in = {1.0f, 1.0f, 1.0f, 1.0f,
                                   1.0f, 1.0f, 1.0f, 1.0f};
        std::array<float, 8> out{};

        // Get the slice up to full gain first.
        mix.accumulate(1, in.data(), 4);
        QCOMPARE(mix.tryDrain(out.data(), 4), 4);
        QVERIFY(std::abs(out[6] - 1.0f) < 0.0001f);

        // Now mute it: the block still arrives, and fades down.
        mix.accumulate(1, in.data(), 4, /*muted*/ true);
        QCOMPARE(mix.tryDrain(out.data(), 4), 4);
        QVERIFY(out[0] < 1.0f);
        QVERIFY(out[2] < out[0]);
        QVERIFY(std::abs(out[6]) < 0.0001f);
    }

};


QTEST_APPLESS_MAIN(TstMasterMixer)
#include "tst_master_mixer.moc"
