// =================================================================
// src/core/audio/MasterMixer.h  (Longpath)
// =================================================================
//
// Phase 3O per-slice mute / volume / pan mixer. Per-slice gain, pan,
// mute and the anti-click ramp are Longpath-original; the ring +
// barrier structure is derived from Thetis, see below.
//
// Phase 3F: reworked from a single shared accumulator into per-slice
// rings behind a readiness barrier, so that N slices produce ONE mixed
// block per audio period instead of N separate pushes.
//
// The structure (per-producer ring + readiness barrier + one summed
// output) follows Thetis's ChannelMaster mixer, read for reference at
// v2.10.3.15:
//
//   aamix.c:237  xMixAudio()  -- per-stream ring, memcpy in, release a
//                                readiness semaphore once a full output
//                                block is queued
//   aamix.c:43   mix_main()   -- WaitForMultipleObjects(nactive, Aready,
//                                TRUE, INFINITE) then sum, then ONE
//                                outbound push
//   aamix.c:486               -- explicit semaphore release when a stream
//                                is deactivated, so a stopped stream can
//                                not wedge the barrier
//
// Three deliberate divergences from that reference, all recorded here
// because they are design decisions rather than translation slips:
//
//  1. No dedicated mixer thread. Thetis needs one because its producers
//     run on different threads. Every Longpath producer is already
//     serialised on the single RxDspWorker DSP thread, so the drain runs
//     inline and skips a thread handoff.
//
//  2. No per-stream resamplers. Thetis resamples inside the mixer
//     because its streams can arrive at different rates. Longpath sizes
//     each stream's DSP block with bufferSizeForRate(), which scales the
//     input size linearly with the sample rate, so every stream emits one
//     64-frame 48 kHz block per period whatever its DDC rate. Cadences
//     match by construction and the rings only ever absorb jitter.
//
//  3. Barrier membership is asymmetric: a slice JOINS implicitly on its
//     first block, but LEAVES only when the slice lifecycle withdraws it
//     through setSliceStreaming(false). That mirrors SetAAudioMixState
//     (aamix.c:522), which is the only way a stream leaves the mix
//     upstream. There is no timeout anywhere, matching mix_main's
//     unbounded WaitForMultipleObjects (aamix.c:43).
//
//     Joining implicitly is safe because it can only ever SHRINK the set
//     the drain waits on, so it cannot cause a slice to be dropped from
//     a mixed block. Leaving implicitly is not safe, and an earlier
//     revision of this file proved it: it demoted a member after two
//     consecutive empty drains. Two DDCs deliver in clumps rather than
//     alternating, so a burst from one slice repeatedly tripped that
//     threshold, and the mixer emitted blocks carrying a single receiver
//     and pushed more blocks than periods had elapsed. That is the
//     2026-07-27 ANAN-G2E bench defect (audio scratchy and robotic with
//     two pans up, clean again as soon as one was closed).
//
//     The cost of this choice is that a missed setSliceStreaming(false)
//     silences the mix until the slice is withdrawn or removed. That is
//     deliberate: a wedge is loud and immediately diagnosable, whereas
//     the timeout it replaces failed quietly, degrading audio in a way
//     that took a bench session to localise.
//
//  4. Up-slew is ported; DOWN-slew is not. Thetis brackets a membership
//     change with both: close_mixer raises slew.dflag and blocks until the
//     fade-out completes before shutting the gates (aamix.c:471-478), then
//     open_mixer fades back in. It can fade out because its mixer thread
//     keeps turning independently of its producers, so it still has output
//     blocks to shape after a stream stops feeding.
//
//     Ours cannot. The drain runs inline on the producer thread
//     (divergence 1), so when the gated slice stops delivering there is no
//     further output to apply a fade-out to: the audio simply stops
//     arriving. Porting the down-slew would mean porting the mixer thread
//     with it. The audible half that is reachable, and the half the bench
//     actually reported, is the resume.
//
// Click-free join and leave is a per-slice gain ramp rather than a port
// of Thetis's upslew/downslew state machine (aamix.c:280-...), which
// gates the MIXED output on whether data is non-zero and is built for
// VAC stream start/stop, not for one slice among several coming and
// going. Ramping the per-slice gain targets our actual artifact and
// keeps the audio-thread path branch-light.
//
// Ported from Thetis sources (structural derivation, not a line-by-line
// translation -- the architecture is upstream's, the semantics are ours):
//   Project Files/Source/ChannelMaster/aamix.c [v2.10.3.15]
//     (per-producer ring + readiness barrier + one summed output)
//
// =================================================================
// Modification history (Longpath):
//   2026-07-27 -- Per-slice mute / volume / pan mixer reworked from a
//                 single shared accumulator into per-slice rings behind
//                 a readiness barrier, so N slices produce ONE mixed
//                 block per audio period instead of N pushes. The ring
//                 + barrier + single-summed-output STRUCTURE is Warren
//                 Pratt's from aamix.c; the per-slice gain / pan / mute
//                 semantics and the anti-click gain ramp are
//                 Longpath-original. Three divergences from the
//                 upstream structure are argued in MasterMixer.h.
//                 Authored by J.J. Boyd (KG4VCF), with AI-assisted
//                 transformation via Anthropic Claude Code.
//   2026-07-27 -- Replaced the stall-demotion heuristic with the explicit
//                 leave that upstream uses. A member is now withdrawn
//                 only by setSliceStreaming(false) or removeSlice(), so
//                 a slice that is merely late can no longer be mistaken
//                 for one that has stopped. Fixes the ANAN-G2E bench
//                 defect where two pans produced scratchy, robotic audio.
//                 Authored by J.J. Boyd (KG4VCF), with AI-assisted
//                 transformation via Anthropic Claude Code.
//   2026-07-27 -- Ported the master up-slew across a membership change.
//                 The raised-cosine window is Warren Pratt's from
//                 create_aaslew (aamix.c:86-92), armed where open_mixer
//                 raises slew.uflag (aamix.c:494-496), and its 10 ms
//                 length is the RX mixer's own tslewup from
//                 cmaster.c:297-313. Fixes the ANAN-G2E bench report of a
//                 "kerplunk at the end of the unkey": a slice re-admitted
//                 after MOX resumed at full amplitude in one sample.
//                 Down-slew is NOT ported; see divergence 4 below.
//                 Authored by J.J. Boyd (KG4VCF), with AI-assisted
//                 transformation via Anthropic Claude Code.
// =================================================================

// --- From aamix.c ---
/*  aamix.c

This file is part of a program that implements a Software-Defined Radio.

Copyright (C) 2014 Warren Pratt, NR0V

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

warren@wpratt.com

*/


#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <limits>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace Longpath {

// Audio-thread-safe per-slice mixing. UI thread mutates per-slice params;
// audio thread reads via atomics. Map structural changes are guarded by a
// mutex (held only on UI thread).
class MasterMixer {
public:
    // UI thread: per-slice gain [0..1] + pan [-1..+1]. Safe to call anytime.
    void setSliceGain(int sliceId, float gain, float pan);

    // UI thread: mute / unmute a slice. The mixer ramps to and from
    // silence rather than switching abruptly, so callers should keep
    // feeding accumulate() while muted; dropping the feed instead
    // produces the click the ramp exists to avoid.
    void setSliceMuted(int sliceId, bool muted);

    // UI thread: remove a slice (e.g. slice destroyed).
    void removeSlice(int sliceId);

    // UI thread: Platz anlegen, falls es ihn noch nicht gibt; Werte eines
    // vorhandenen Platzes bleiben. Alle Plaetze muessen stehen, bevor der
    // Misch-Thread laeuft: er liest die Tabelle ohne Schloss.
    void ensureSlice(int sliceId);
    bool hasSlice(int sliceId) const;

    // Control thread: admit a slice to the readiness barrier, or withdraw
    // it. This is the ONLY way a slice stops being waited on, short of
    // removeSlice(); there is no timeout that will do it for you. Call it
    // with false whenever a slice stops being fed while its entry lives
    // on, e.g. when its stream is deactivated or a pan is closed.
    //
    // Ports the role of SetAAudioMixState (Thetis aamix.c:522
    // [v2.10.3.15]), which clears the stream's bit in a->active, drops it
    // from the Aready wait set and shuts its accept[] gate.
    //
    // Withdrawing invalidates what the slice already queued, and
    // re-admitting does not re-enrol it on its own: it rejoins on its
    // next delivered block, fading back in over the ramp.
    void setSliceStreaming(int sliceId, bool streaming);

    // UI thread: mark a slot as an OPPORTUNISTIC contributor, i.e. one
    // that feeds only sometimes. Opportunistic slots are mixed in
    // whenever they have audio but are never barrier members, so they
    // cannot hold up a drain.
    //
    // The TX monitor is the case this exists for: it feeds only during
    // MOX, and without the opt-out it would enrol on its first block,
    // stall the mix for kStallTolerance drains when it stopped, and do
    // that again on every transition.
    void setSliceOpportunistic(int sliceId, bool opportunistic);

    // Eine Quelle ueber das Internet (KiwiSDR) liefert ihren Ton in Schueben mit
    // Luecken von 0,5..1 s; der Standard-Polster (max. ~43 ms) war dafuer zu klein
    // und der Ton knackte (Betreiber 2026-11-25). Je Scheibe: Startpolster und
    // Obergrenze in Frames. Nur fuer opportunistische Scheiben.
    void setSliceCushion(int sliceId, int startFrames, int maxFrames);

    // Nach einer GEWOLLTEN Pause (Sendesperre, Nachhoeren): das Polster
    // faengt wieder beim Startwert an. Sonst zaehlte jede Pause als
    // Netzaussetzer und verdoppelte den Tonverzug bis zur Obergrenze
    // (2026-11-28). Wirkt beim naechsten Zug.
    void restartSliceCushion(int sliceId);
    // Das Polster dieser Scheibe wieder auf die Vorgaben stellen -- die
    // Kennung kann danach eine andere Quelle tragen.
    void resetSliceCushion(int sliceId);


    // Audio thread: queue a slice's stereo block. samples is interleaved
    // L/R float32, frames = sample pairs. Enrols the slice as a barrier
    // member. Drop-oldest if the ring overflows, matching PortAudioBus's
    // overrun policy: a stall costs a brief gap, never scrambled frames.
    // `muted` rides in as an argument because the caller is the audio
    // thread: setSliceMuted() takes the slice-map mutex and must not be
    // reached from there. Mute is applied as a ramp TARGET, so a muted
    // slice fades out over the ramp rather than cutting.
    // `opportunisticOnly`: der Block stammt von einer fremden Quelle und
    // wurde dem Misch-Thread nachgereicht. Ist die Quelle inzwischen
    // abgeschaltet, wird er verworfen -- sonst traete der Platz der
    // Schranke bei und hielte, weil nichts mehr nachkommt, den ganzen Ton an.
    void accumulate(int sliceId, const float* samples, int frames,
                    bool muted = false, bool opportunisticOnly = false);


    // Audio thread: sum one block if every barrier member has frames
    // ready, and return how many frames were written to out. Returns 0
    // when the barrier is not satisfied, in which case the caller must
    // NOT push -- that is the whole point, one push per audio period
    // regardless of how many slices fed it.
    //
    // out is interleaved L/R float32 and must hold maxFrames * 2 floats.
    int tryDrain(float* out, int maxFrames);

    // Test seam: ramp length in frames (default kDefaultRampFrames).
    void setRampFrames(int frames);

    // Control thread: slew length for THIS instance, in frames. 0 disables
    // the fade entirely.
    //
    // The speakers mixer wants the 10 ms raised cosine (Thetis
    // cmaster.c:297-313 [v2.10.3.15], tslewup 0.010). The anti-VOX mixer
    // wants none: Thetis creates its "anti-vox mixer" with 0.000 on all
    // four slew parameters (cmaster.c:159-175 [v2.10.3.15]), because the
    // DEXP reference must be amplitude-faithful from the first sample
    // after a transition.
    //
    // upSlewWindow() builds its cosine table sized for kSlewUpFrames, so an
    // arbitrary length would index past the end of it. Only 0 (disabled)
    // and kSlewUpFrames (the default) are reachable; anything else clamps
    // to kSlewUpFrames.
    void setSlewUpFrames(int frames);

    // Test seam: how many barrier members are currently enrolled.
    int producingSliceCount() const;

#ifdef LONGPATH_BUILD_TESTS
    // Deterministic race seam: runs after the readiness barrier admits a
    // drain and before any ring cursor is advanced.
    // Pruefstand: Uhr des Taktgebers in Nanosekunden (groesser 0).
    void setClockForTest(std::function<std::int64_t()> clock)
    {
        m_clockForTest = std::move(clock);
    }
    void setDrainAdmissionHookForTest(std::function<void()> hook)
    {
        m_drainAdmissionHookForTest = std::move(hook);
    }
#endif

private:
    // 5 ms at 48 kHz. Long enough to be inaudible on a join or a mute,
    // short enough that it never smears a real signal.
    static constexpr int kDefaultRampFrames = 240;

    // Ring depth in blocks. Cadences match by construction (see the
    // header note), so this only has to cover jitter, not drift.
    static constexpr int kRingBlocks = 4;

    // Ring depth for OPPORTUNISTIC slots (the TX monitor), in producer
    // blocks. These slots do not share the barrier's cadence guarantee:
    // the monitor produces 64-frame blocks every ~1.33 ms, but tryDrain
    // runs at the RX block cadence (~1024 frames / ~21 ms). Four
    // producer blocks (256 frames) held 5 ms of a 21 ms drain period,
    // so drop-oldest discarded three quarters of the waveform every
    // cycle — heard on the bench (2026-08-11, ANAN-G2) as the monitor
    // voice shredded into 5 ms shards. 64 blocks × 64 frames = 4096
    // frames ≈ 85 ms: two full drain periods plus start-up phase
    // offset. Production and drain run off the same radio clock, so
    // the backlog is a constant phase offset, not a drift — the ring
    // has to absorb it once, not forever. 128 blocks (~170 ms) so the
    // adaptive cushion's worst case (n + 2 × kOpportunisticCushionMax)
    // still fits without tripping drop-oldest.
    static constexpr int kOpportunisticRingBlocks = 128;

    // Starting slack an opportunistic slot must buffer beyond one
    // drain block before it becomes audible (see SliceState::primed /
    // cushion). Four monitor blocks ≈ 5 ms — the clean-LAN latency.
    static constexpr int kOpportunisticPrimeMarginFrames = 256;
    // Ohne Taktquelle: wie viele Zuege eine "nebenher"-Quelle ohne neue Daten
    // noch als lebend gilt und den Takt vorgeben kann.
    static constexpr int kPacerLiveDrains = 24;
    // ... und nach wie vielen Nanosekunden ohne Lieferung sie den Takt
    // abgibt, wenn eine andere liefert. Ein Kiwi schickt alle 43 ms.
    static constexpr std::int64_t kPacerStallNs = 200000000;

    // Upper bound for the adaptive cushion: ~43 ms. Reached only on
    // links whose jitter actually demanded every doubling step; the
    // offline cadence simulation needed it for the WLAN-clumping
    // profile (σ=8 ms drain jitter), which then runs click-free.
    static constexpr int kOpportunisticCushionMaxFrames = 2048;

    // Master up-slew across a membership change, applied to the MIXED
    // output. Without it a slice re-admitted after a transmission resumes
    // at full amplitude in a single sample, which is the "kerplunk at the
    // end of the unkey" from the 2026-07-27 G2E bench.
    //
    // Thetis fades instead: open_mixer raises the upslew flag and blocks
    // until it finishes (aamix.c:493-505 [v2.10.3.15]), and every
    // membership change runs through close_mixer / open_mixer via
    // SetAAudioMixState (aamix.c:522).
    //
    // 10 ms, from the RX mixer's own parameters. create_aamix is called
    // with tdelayup 0.000 / tslewup 0.010 / tdelaydown 0.000 /
    // tslewdown 0.010 at cmaster.c:297-313 [v2.10.3.15]. Note the VAC
    // mixer passes 0.0 for all four (ivac.c:106), so this is specifically
    // the RX path's number, not a global default.
    //
    // Frames rather than seconds because the mixed output is always
    // 48 kHz here (kBufferBaseRate), so Thetis's
    //   ntup = (int)(tslewup * outrate)          [aamix.c:79]
    // is a compile-time constant for us: 0.010 * 48000.
    static constexpr int kSlewUpFrames = 480;

    // The raised-cosine rise, built once. Ported from create_aaslew
    // (aamix.c:86-92 [v2.10.3.15]):
    //   delta = PI / (double)a->slew.ntup;
    //   theta = 0.0;
    //   for (i = 0; i <= a->slew.ntup; i++)
    //   {
    //       a->slew.cup[i] = 0.5 * (1.0 - cos (theta));
    //       theta += delta;
    //   }
    static const float* upSlewWindow();

    struct SliceState {
        std::atomic<float> gain{1.0f};
        std::atomic<float> pan{0.0f};
        std::atomic<bool>  muted{false};

        // Lifecycle generation. The control thread increments the atomic
        // when it withdraws a slice; the audio thread acknowledges that
        // intent by resetting the ring before accepting a new block.
        std::atomic<std::uint32_t> streamGeneration{0};

        // Audio thread only, past this point.
        std::uint32_t ringGeneration{0};
        std::vector<float> ring;      // interleaved stereo, capacity frames*2
        int capFrames{0};
        int rd{0};
        int wr{0};
        int avail{0};

        // Barrier membership, in two parts. `streaming` is the lifecycle's
        // intent, written on the control thread by setSliceStreaming();
        // `producing` is actual membership, set on the audio thread once a
        // streaming slice has delivered a block. Both are atomic because
        // the two threads read and write them concurrently.
        //
        // `streaming` defaults true so a slice nobody explicitly manages
        // behaves as it always did: it joins on its first block. Only the
        // LEAVE needs the lifecycle's say-so.
        std::atomic<bool> streaming{true};
        std::atomic<bool> producing{false};

        // Never a barrier member; mixed in when it happens to have
        // audio. Written on the UI thread before streaming starts.
        std::atomic<bool> opportunistic{false};

        // A jitter cushion was tried here and removed. The reasoning
        // was sound and the number was not: an opportunistic slot that
        // is short has min(n, avail) taken from it, which stops the
        // waveform partway through the block — a real defect. But the
        // cushion asked for 1024 frames of slack before the slot would
        // be heard, and ensureRing sized every ring to four PRODUCER
        // blocks — 256 frames for the 64-frame monitor. The condition
        // could never be met, so the monitor went permanently silent.
        //
        // The larger ring landed 2026-08-11 (bench: monitor audible but
        // shredded into 5 ms shards): ensureRing now sizes opportunistic
        // slots to kOpportunisticRingBlocks producer blocks, enough to
        // hold a full drain period of 64-frame monitor blocks with
        // headroom. See kOpportunisticRingBlocks for the arithmetic.
        //
        // And with the ring able to hold it, the cushion is back in its
        // correct form (same bench, second pass: voice clear but a
        // light periodic scratch). `primed` below: an opportunistic
        // slot stays silent until it has buffered a full drain block
        // plus `cushion` frames of slack, then contributes exactly n
        // frames per drain. If it ever runs dry it de-primes, doubles
        // the cushion (bounded), and silently re-buffers — converting
        // per-drain micro-gap chatter into a couple of adaptation
        // steps that then never recur. Audio-thread only, deliberately
        // NOT staged like rd/avail: an aborted drain consumes nothing,
        // so the next drain re-evaluates and reaches the same answer.
        //
        // The cushion is ADAPTIVE (third bench pass, 2026-08-11, and an
        // offline cadence simulation that reproduced the bench): a
        // fixed 256-frame cushion is smaller than real UDP jitter, so
        // the slot starved ~5×/s on a normal network — the scratch.
        // The simulation (64-frame producer, 1024-frame drains, both
        // with measured-realistic jitter) converges to ZERO
        // discontinuities in steady state for every profile from
        // lockstep through WLAN clumping once the cushion doubles on
        // starvation; a decay probe was tried and removed because each
        // downward probe bought 1-2 ms of latency at the price of an
        // audible click. Latency is therefore only ever spent where
        // the link's observed jitter demanded it, and stays.
        bool primed{false};
        int  cushion{0};
        // Zuege seit der letzten Lieferung (nur Audio-Thread). Wer lange
        // nichts geliefert hat, taugt nicht als Taktgeber (siehe tryDrain).
        int  idleDrains{1000000};
        // Uhrzeit der letzten Lieferung (nur Audio-Thread, wie idleDrains).
        std::int64_t lastDeliveryNs{0};
        std::atomic<int> cushionStart{0};   // 0 = kOpportunisticPrimeMarginFrames
        std::atomic<int> cushionMax{kOpportunisticCushionMaxFrames};
        std::atomic<bool> cushionRestart{false};
        // One-shot: this drain plays the slot's residue with gain
        // target 0 (fade-out) because it just starved. Audio-thread
        // only, consumed where the gain targets are computed.
        bool fadeOut{false};
        // Two-phase trim: a backlog over the cap is announced one
        // drain early (that block fades out), executed at the next
        // drain entry (drop, then fade back in). Both edges of the
        // skip are ramped that way — the one-phase trim left a hard
        // falling edge no fade could mask retroactively, and the
        // 50-seed cadence sweep only reached zero steady-state
        // discontinuities in every profile once both edges faded.
        bool trimPending{false};

        // Ramped gains. Start at silence so a slice's first block fades
        // in instead of stepping in.
        float curL{0.0f};
        float curR{0.0f};

        // Audio-thread-only transactional drain state. tryDrain computes
        // against these snapshots and commits them only after the control
        // thread's membership epoch is still stable.
        int stagedRd{0};
        int stagedAvail{0};
        float stagedCurL{0.0f};
        float stagedCurR{0.0f};
        bool drainStaged{false};
    };

    // Grow (or first-allocate) a slice's ring to hold kRingBlocks blocks.
    static void ensureRing(SliceState& st, int frames);


    // Map guarded by m_sliceMapMutex on structural changes. Audio-thread
    // find() is a lock-free const lookup; this is safe under the invariant
    // that slice creation/removal happens only at startup/connect, not
    // mid-stream. Parameter mutation is lock-free via atomics.
    std::unordered_map<int, SliceState> m_slices;
    mutable std::mutex m_sliceMapMutex;

    int m_rampFrames{kDefaultRampFrames};

    // Slew length for this instance, in frames. Guarded by
    // m_sliceMapMutex on writes (setSlewUpFrames); read by the audio
    // thread in tryDrain() without a lock, the same plain-member pattern
    // m_rampFrames already uses. Only 0 or kSlewUpFrames is ever stored,
    // see setSlewUpFrames(), so the audio thread never has to bounds-check
    // against anything other than those two values.
    int m_slewUpFrames{kSlewUpFrames};

    // Position in the up-slew window. Starts COMPLETE, so a mixer nobody
    // has touched behaves exactly as before and only an explicit
    // membership change arms the fade. Written by the audio thread as it
    // advances, reset to 0 by setSliceStreaming() on the control thread,
    // which is Thetis's open_mixer raising the upslew flag.
    std::atomic<int> m_slewPos{kSlewUpFrames};

    // Wer zuletzt den Takt vorgab (nur Audio-Thread). Er behaelt ihn, bis
    // er stockt oder eine besser geeignete Quelle da ist.
    int m_pacerId{std::numeric_limits<int>::min()};
    std::int64_t nowNs() const;

    // Advanced after every streaming-state publication. A drain admitted
    // under one epoch must not commit ring cursors or return audio under
    // another.
    std::atomic<std::uint64_t> m_membershipEpoch{0};

#ifdef LONGPATH_BUILD_TESTS
    std::function<void()> m_drainAdmissionHookForTest;
    std::function<std::int64_t()> m_clockForTest;
#endif
};

} // namespace Longpath
