// =================================================================
//
// Independently implemented from the Thetis console — diese Datei
// traegt KEINEN uebernommenen Inhalt. Die einzige geborgte Zahl der
// Klasse (kTuneSettleMs = 300, console.cs:44743 [@852bf0e]) steht im
// Kopf SwrSweepController.h, und der traegt dafuer den woertlichen
// Lizenzblock und eine PROVENANCE-Zeile. Die zwei Thetis-Erwaehnungen
// weiter unten sind Prosa UEBER die Bandtabelle des BandPlanGuard,
// keine Uebernahme.
// src/core/SwrSweepController.cpp  (Longpath)
// =================================================================
//
// See SwrSweepController.h and the design doc
// docs/architecture/2026-08-13-swr-sweep-analyzer-design.md.
//
// =================================================================
// Modification history (Longpath):
//   2026-08-13 — Created by Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude
//                 (Cowork).
//   2026-09-21 — beginMeasure() emits measureWindowOpened(index) once
//                 the dwell timer is armed. Martin Fischer, AI-assisted
//                 via Anthropic Claude.
// =================================================================

#include "SwrSweepController.h"

#include "core/MoxController.h"
#include "core/LogCategories.h"
#include "core/safety/RegionSetting.h"

#include <QDateTime>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace Longpath {

// ---------------------------------------------------------------------------
// SwrSweepResult
// ---------------------------------------------------------------------------

quint64 SwrSweepResult::resonanceHz() const
{
    quint64 f = 0;
    double best = 1e9;
    for (const SwrSweepPoint& p : points) {
        if (p.swr > 0.0 && p.swr < best) {
            best = p.swr;
            f = p.freqHz;
        }
    }
    return f;
}

double SwrSweepResult::minSwr() const
{
    double best = 0.0;
    for (const SwrSweepPoint& p : points) {
        if (p.swr > 0.0 && (best <= 0.0 || p.swr < best)) {
            best = p.swr;
        }
    }
    return best;
}

int SwrSweepResult::validPoints() const
{
    int n = 0;
    for (const SwrSweepPoint& p : points) {
        if (p.swr > 0.0) { ++n; }
    }
    return n;
}

// ---------------------------------------------------------------------------
// SwrSweepPlan
// ---------------------------------------------------------------------------

SwrSweepPlan SwrSweepPlan::forBand(Band b)
{
    SwrSweepPlan plan;
    plan.band = b;
    // 60 m is channelized (US block) — excluded in v1, design doc
    // §Deferred. GEN / WWV / XVTR / SWL are not TX bands at all.
    if (b == Band::Band60m) {
        return plan;
    }
    double lo = 0.0;
    double hi = 0.0;
    if (!bandRangeHz(b, lo, hi)) {
        return plan;
    }
    plan.startHz = static_cast<quint64>(lo);
    plan.stopHz  = static_cast<quint64>(hi);
    return plan;
}

bool SwrSweepPlan::clipToGuard(const safety::BandPlanGuard& guard,
                               std::optional<safety::Region> region,
                               DSPMode mode)
{
    if (!isValid() || points < kMinPoints || points > kMaxPoints) {
        return false;
    }
    // A range plan was built segment by segment against this same
    // guard, and every one of its frequencies is already inside an
    // allocation. Running the contiguous-run clip over it would be
    // actively wrong: it keeps first-valid..last-valid, which for a
    // 80 m + 20 m plan means everything between them as well.
    if (!freqs.isEmpty()) {
        return true;
    }
    // Probe every planned point once; keep the contiguous valid run
    // containing the band middle (regional edges only ever trim the
    // ends, so first-valid..last-valid is that run).
    int firstValid = -1;
    int lastValid  = -1;
    for (int i = 0; i < points; ++i) {
        const auto f = static_cast<std::int64_t>(freqAt(i));
        // No region configured: allow only what every region allows.
        // See safety/RegionSetting.h — the alternative was defaulting
        // to the widest plan, and that is how a sweep on 80 m reached
        // 4.000 MHz for a station in Region 1.
        const bool allowed =
            region ? guard.isValidTxFreq(*region, f, mode, /*extended=*/false)
                   : safety::isValidTxFreqEverywhere(guard, f, mode, false);
        if (allowed) {
            if (firstValid < 0) {
                firstValid = i;
            }
            lastValid = i;
        }
    }
    if (firstValid < 0 || (lastValid - firstValid + 1) < kMinPoints) {
        return false;
    }
    const quint64 newStart = freqAt(firstValid);
    const quint64 newStop  = freqAt(lastValid);
    startHz = newStart;
    stopHz  = newStop;
    points  = lastValid - firstValid + 1;
    return true;
}

SwrSweepPlan SwrSweepPlan::forRange(double startLoHz, double stopHiHz,
                                    const safety::BandPlanGuard& guard,
                                    std::optional<safety::Region> region,
                                    DSPMode mode, int totalPoints)
{
    SwrSweepPlan plan;
    plan.band = Band::GEN;          // no single band owns a range
    if (!(stopHiHz > startLoHz) || startLoHz <= 0.0) {
        return plan;
    }

    auto allowed = [&](std::int64_t f) {
        // ── 60 m is excluded here as it is in forBand ────────────────
        //
        // forBand refuses 60 m outright: channelized, deferred in v1.
        // forRange went through BandPlanGuard instead and let it back
        // in, and the guard's Europe row is
        //
        //     { Band::Band60m, 5'100'000, 5'500'000 }
        //
        // — four hundred kilohertz, ported verbatim from Thetis. The
        // actual Region 1 allocation is 5.3515 to 5.3665 MHz, fifteen
        // kilohertz, and this program's OWN band table in
        // core/antenna/AmateurBands.cpp says exactly that. Two tables,
        // a factor of twenty-seven apart, and the permissive one is the
        // one that gates the transmitter.
        //
        // So a range sweep across HF in Region 1 keyed from 5.100 to
        // 5.500 MHz: 385 kHz of it outside the allocation. That is the
        // same fault as the 80 m one this morning, in a feature I wrote
        // this afternoon, and it reached the air before I found it.
        //
        // Excluding 60 m from range sweeps stops it now. Correcting the
        // guard table is the real repair and is not mine to make while
        // Martin is away: it narrows what MOX permits for every
        // European operator, and some countries hold more than the
        // IARU 15 kHz.
        // The span below covers every 60 m row in every table — the
        // guard's widest is Europe's 5.100 to 5.500 — rather than
        // bandFromFrequency's 5.330 to 5.410, which is the US block and
        // would have left 5.100 to 5.330 and 5.410 to 5.500 still open.
        // I wrote that narrower version first and caught it by putting
        // the two ranges side by side.
        //
        // Nothing between 5.0 and 5.6 MHz is amateur spectrum outside
        // 60 m, so a blunt window costs nothing.
        constexpr std::int64_t k60mLo = 5'000'000;
        constexpr std::int64_t k60mHi = 5'600'000;
        if (f >= k60mLo && f <= k60mHi) {
            return false;
        }
        return region
            ? guard.isValidTxFreq(*region, f, mode, /*extended=*/false)
            : safety::isValidTxFreqEverywhere(guard, f, mode, false);
    };

    // ── Find the segments ────────────────────────────────────────────
    //
    // Walk the range on a 1 kHz grid and collect the runs the guard
    // permits. 28 MHz is 28 000 probes, which costs nothing and is
    // finer than any band edge in the tables.
    //
    // Both ends of a run land INSIDE the allocation, never on the edge
    // and never past it: the first permitted sample is at or above the
    // true lower edge, the last is at or below the upper one. Rounding
    // in the safe direction is the only rounding available here.
    constexpr std::int64_t kProbeHz = 1000;
    struct Seg { std::int64_t lo; std::int64_t hi; };
    QVector<Seg> segs;
    {
        const auto from = static_cast<std::int64_t>(startLoHz);
        const auto to   = static_cast<std::int64_t>(stopHiHz);
        // Snap the start up to the grid so the probe points are round
        // numbers — a segment edge at 7.000 000 rather than 7.000 137.
        std::int64_t f = ((from + kProbeHz - 1) / kProbeHz) * kProbeHz;
        bool inRun = false;
        for (; f <= to; f += kProbeHz) {
            if (allowed(f)) {
                if (!inRun) { segs.append({f, f}); inRun = true; }
                else        { segs.back().hi = f; }
            } else {
                inRun = false;
            }
        }
    }
    if (segs.isEmpty()) {
        plan.note = QStringLiteral(
            "In %1 bis %2 MHz liegt kein Bereich, auf dem gesendet "
            "werden darf. Prüfe Setup → Allgemein → Region.")
            .arg(startLoHz / 1e6, 0, 'f', 3)
            .arg(stopHiHz / 1e6, 0, 'f', 3);
        return plan;   // still invalid: startHz stays 0
    }

    // ── One band, or nothing ─────────────────────────────────────────
    //
    // See the header for why this stopped crossing band edges. A range
    // that spans several allocations can only be measured in the
    // allocated pieces, and no arrangement of those pieces reads as the
    // continuous curve that was asked for. Say so, rather than deliver
    // a twelfth of the range and let the picture imply the rest.
    if (segs.size() > 1) {
        QStringList spans;
        spans.reserve(static_cast<int>(segs.size()));
        for (const Seg& s : segs) {
            spans << QStringLiteral("%1–%2")
                         .arg(double(s.lo) / 1e6, 0, 'f', 3)
                         .arg(double(s.hi) / 1e6, 0, 'f', 3);
        }
        plan.note = QStringLiteral(
            "%1 bis %2 MHz überspannt %3 getrennte Bandbereiche "
            "(%4 MHz). Dazwischen darf das Funkgerät nicht senden — es "
            "wäre also nur ein Bruchteil der Strecke gemessen.\n\n"
            "Miss ein Band auf einmal, oder nimm für den ganzen Bereich "
            "den VNA und lade die .s1p über „VNA-Referenz…“.")
            .arg(startLoHz / 1e6, 0, 'f', 3)
            .arg(stopHiHz / 1e6, 0, 'f', 3)
            .arg(static_cast<int>(segs.size()))
            .arg(spans.join(QStringLiteral(", ")));
        return plan;   // invalid: startHz stays 0
    }

    // ── Share the points out ─────────────────────────────────────────
    //
    // Integer division loses the remainder, and with the point count at
    // its minimum that loss is enough to fail the plan: 11 points over
    // two segments gives 5 each, so 10 in all, and startSweep refuses
    // anything under kMinPoints with "Sweep plan invalid" — a sentence
    // that tells the operator nothing about what to change.
    //
    // Eleven is the spin box's lower stop and a range over two bands is
    // the ordinary case, so this was reachable by anyone who turned the
    // points down. Found by working the arithmetic out on paper an hour
    // after writing it; nothing in the tests covered the boundary.
    //
    // So the share is raised until the whole plan clears the floor, and
    // then clamped so it cannot run past the ceiling either.
    const int n    = static_cast<int>(segs.size());
    const int want = std::max(totalPoints, kMinPoints);
    int per = std::max(kMinPerSegment, want / n);
    if (per * n < kMinPoints) {
        per = (kMinPoints + n - 1) / n;          // ceil
    }
    if (per * n > kMaxPoints) {
        per = std::max(1, kMaxPoints / n);
    }

    for (const Seg& s : segs) {
        const int first = static_cast<int>(plan.freqs.size());
        if (s.hi <= s.lo || per <= 1) {
            plan.freqs.append(static_cast<quint64>((s.lo + s.hi) / 2));
        } else {
            for (int i = 0; i < per; ++i) {
                const double t = double(i) / double(per - 1);
                plan.freqs.append(static_cast<quint64>(
                    double(s.lo) + t * double(s.hi - s.lo) + 0.5));
            }
        }
        plan.segments.append(
            {first, static_cast<int>(plan.freqs.size()) - 1});
    }

    plan.points  = static_cast<int>(plan.freqs.size());
    plan.startHz = plan.freqs.first();
    plan.stopHz  = plan.freqs.last();
    // A single-point plan would make startHz == stopHz and read as
    // invalid, which is the right answer for something unmeasurable.
    return plan;
}

quint64 SwrSweepPlan::freqAt(int index) const
{
    // A range sweep carries its own list because its points are not
    // evenly spaced — they cluster inside the bands and skip what lies
    // between them.
    if (!freqs.isEmpty()) {
        if (index < 0) { return freqs.first(); }
        if (index >= freqs.size()) { return freqs.last(); }
        return freqs.at(index);
    }
    if (points <= 1) {
        return startHz;
    }
    const double t = static_cast<double>(index)
                     / static_cast<double>(points - 1);
    return startHz
           + static_cast<quint64>(t * static_cast<double>(stopHz - startHz)
                                  + 0.5);
}

// ---------------------------------------------------------------------------
// SwrSweepController
// ---------------------------------------------------------------------------

SwrSweepController::SwrSweepController(QObject* parent)
    : QObject(parent)
{
    m_stepTimer.setSingleShot(true);
    connect(&m_stepTimer, &QTimer::timeout, this, [this]() {
        switch (m_state) {
        case State::Baseline:
            beginKeying();
            break;
        case State::Keying:
            // Carrier is up and settled — measure the first point.
            stepToNextPoint();
            break;
        case State::Settling:
            beginMeasure();
            break;
        case State::Measuring:
            closePoint();
            break;
        case State::Finishing: {
            // Tune released and settled: restore the operator's TX
            // frequency and hand out the result.
            if (m_txFreqRestoreFn) {
                m_txFreqRestoreFn();
            }
            m_state = State::Idle;
            const SwrSweepResult result = m_result;
            m_result = SwrSweepResult{};
            emit sweepFinished(result);
            break;
        }
        case State::Idle:
            break;
        }
    });

    m_watchdog.setSingleShot(true);
    connect(&m_watchdog, &QTimer::timeout, this, [this]() {
        if (m_state == State::Measuring || m_state == State::Settling
            || m_state == State::Keying || m_state == State::Baseline) {
            abortSweep(QStringLiteral(
                "No PA telemetry for %1 ms — link or radio gone")
                    .arg(m_telemetryTimeoutMs));
        }
    });
}

double SwrSweepController::swrFromWatts(double fwdW, double revW)
{
    if (fwdW < kMinFwdW) {
        return 0.0;   // bridge noise, not a measurement
    }
    if (revW < 0.0) {
        revW = 0.0;
    }
    if (revW >= fwdW) {
        return 99.0;
    }
    const double gamma = std::sqrt(revW / fwdW);
    if (gamma >= 0.999) {
        return 99.0;
    }
    const double swr = (1.0 + gamma) / (1.0 - gamma);
    return swr > 99.0 ? 99.0 : swr;
}

void SwrSweepController::setTimingsForTest(int tuneSettleMs,
                                           int telemetryTimeoutMs)
{
    m_tuneSettleMs       = tuneSettleMs;
    m_telemetryTimeoutMs = telemetryTimeoutMs;
}

bool SwrSweepController::startSweep(const SwrSweepPlan& plan)
{
    if (m_state != State::Idle) {
        emit reasonChanged(QStringLiteral("Sweep already running"));
        return false;
    }
    if (!plan.isValid() || plan.points < SwrSweepPlan::kMinPoints
        || plan.points > SwrSweepPlan::kMaxPoints) {
        emit reasonChanged(QStringLiteral("Sweep plan invalid"));
        return false;
    }
    if (!m_mox || !m_txFrequencyFn || !m_txFreqRestoreFn) {
        emit reasonChanged(QStringLiteral("Sweep backend not wired"));
        return false;
    }
    if (m_readyFn && !m_readyFn()) {
        emit reasonChanged(QStringLiteral(
            "Not connected / not powered — sweep refused"));
        return false;
    }
    if (m_refusalFn) {
        const QString why = m_refusalFn();
        if (!why.isEmpty()) {
            emit reasonChanged(why);
            return false;
        }
    }
    if (m_mox->state() != MoxState::Rx) {
        emit reasonChanged(QStringLiteral(
            "Radio is transmitting — sweep refused"));
        return false;
    }

    m_plan   = plan;
    m_plan.settleMs = std::max(m_plan.settleMs, m_minSettleMs);
    m_plan.dwellMs  = std::max(m_plan.dwellMs, m_minDwellMs);
    if (m_edgeGuardHz > 0
        && m_plan.stopHz > m_plan.startHz + 3 * m_edgeGuardHz) {
        m_plan.startHz += m_edgeGuardHz;
        m_plan.stopHz  -= m_edgeGuardHz;
        for (quint64& f : m_plan.freqs) {
            f = std::clamp(f, m_plan.startHz, m_plan.stopHz);
        }
    }
    m_result = SwrSweepResult{};
    m_result.band = plan.band;
    m_result.startedAt = QDateTime::currentDateTime();
    if (m_antennaLabelFn) {
        m_result.antennaLabel = m_antennaLabelFn();
    }
    m_index = 0;
    m_highSwrRun = 0;
    m_deadRun = 0;
    m_baseAcc = 0.0;
    m_baseRevAcc = 0.0;
    m_baseN = 0;
    m_baselineRaw = 0;
    m_baselineRevRaw = 0;
    m_sawAnyRaw = false;

    // ── Baseline first, carrier second ───────────────────────────────
    //
    // Before anything is keyed, watch the forward ADC for one settle
    // window with the transmitter OFF. That idle reading is what every
    // measurement is then judged against.
    //
    // It replaces a fixed half-watt floor that was right for a 100 W
    // radio and wrong for the ten-watt one this is meant to serve on a
    // summit. A coupler's noise is a property of the board and the day;
    // asking the board is more honest than a table, and it costs one
    // settle window of doing nothing.
    m_state = State::Baseline;
    m_lastTelemetryMs = QDateTime::currentMSecsSinceEpoch();
    m_watchdog.start(m_telemetryTimeoutMs);
    m_stepTimer.start(m_tuneSettleMs);
    emit sweepStarted(m_plan);
    emit progressChanged(0, m_plan.points);
    qCInfo(lcConnection).nospace()
        << "SWR sweep started: " << bandLabel(m_plan.band)
        << " " << m_plan.startHz << ".." << m_plan.stopHz
        << " Hz, " << m_plan.points << " points";
    return true;
}

void SwrSweepController::abortSweep(const QString& reason)
{
    if (m_state == State::Idle || m_state == State::Finishing) {
        return;
    }
    qCInfo(lcConnection) << "SWR sweep aborted:" << reason;
    finish(false, reason);
}

void SwrSweepController::keyTune(bool on)
{
    if (m_tuneFn) { m_tuneFn(on); return; }
    // No orchestrated path injected: key the bare state machine. Right
    // for the tests, and wrong on real hardware — which is exactly the
    // fault this function was extracted to fix, so it is not silent.
    if (m_mox) {
        qCWarning(lcConnection)
            << "SWR sweep: keying MoxController directly — no tune path "
               "injected, so the drive level will not be pushed and the "
               "carrier will be far below tune power";
        m_mox->setTune(on);
    }
}

void SwrSweepController::beginKeying()
{
    // Latch the idle reading. No samples at all means the link went
    // quiet during the window; the watchdog handles that, and a zero
    // baseline is the safe assumption either way.
    m_baselineRaw = (m_baseN > 0)
        ? static_cast<quint16>(m_baseAcc / m_baseN + 0.5)
        : 0;
    m_baselineRevRaw = (m_baseN > 0)
        ? static_cast<quint16>(m_baseRevAcc / m_baseN + 0.5)
        : 0;
    m_result.baselineRaw    = m_baselineRaw;
    m_result.baselineRevRaw = m_baselineRevRaw;

    // Key the carrier through the fully-gated TUNE path. Every existing
    // safety check (band plan, CW block, TX inhibit) runs inside; a
    // refusal leaves MoxController in Rx.
    //
    // This used to sit in startSweep(), which could then return false.
    // It cannot any more — the sweep has already been announced — so a
    // refusal goes out through finish() like every other exit.
    keyTune(true);
    if (m_mox->state() == MoxState::Rx) {
        finish(false, QStringLiteral(
            "TUNE was refused (band plan / safety gate)"));
        return;
    }

    m_state = State::Keying;
    m_stepTimer.start(m_tuneSettleMs);
}

void SwrSweepController::stepToNextPoint()
{
    if (m_index >= m_plan.points) {
        finish(true, QString());
        return;
    }
    const quint64 f = m_plan.freqAt(m_index);
    m_txFrequencyFn(f);
    m_state = State::Settling;
    m_stepTimer.start(m_plan.settleMs);
}

void SwrSweepController::beginMeasure()
{
    m_accFwd = 0.0;
    m_accRev = 0.0;
    m_accN   = 0;
    m_accFwdRawPeak = 0;
    m_accRevRawPeak = 0;
    m_state  = State::Measuring;
    m_stepTimer.start(m_plan.dwellMs);
    emit measureWindowOpened(m_index);
}

void SwrSweepController::ingestTelemetry(double fwdW, double revW,
                                         quint16 fwdRaw, quint16 revRaw)
{
    if (m_state == State::Idle || m_state == State::Finishing) {
        return;
    }
    m_lastTelemetryMs = QDateTime::currentMSecsSinceEpoch();
    m_watchdog.start(m_telemetryTimeoutMs);
    if (fwdRaw > 0 || revRaw > 0) { m_sawAnyRaw = true; }

    // The idle window, before anything is keyed.
    if (m_state == State::Baseline) {
        m_baseAcc    += fwdRaw;
        m_baseRevAcc += revRaw;
        ++m_baseN;
        return;
    }
    if (m_state != State::Measuring) {
        return;
    }
    m_accFwd += fwdW;
    m_accRev += revW;
    // Peak rather than mean: the question the raw count answers is
    // "did the board EVER report anything", and an average over a
    // 220 ms dwell buries a single honest sample under the silence
    // either side of it.
    m_accFwdRawPeak = std::max(m_accFwdRawPeak, fwdRaw);
    m_accRevRawPeak = std::max(m_accRevRawPeak, revRaw);
    ++m_accN;
}

// ── Why a sweep measured nothing ─────────────────────────────────────
//
// Three different faults used to share two sentences, and the fork
// between them was made on WATTS — which is precisely the number the
// baseline work exists because we cannot trust.
//
// The case that exposed it: the coupler ADC sits at 41 counts and never
// moves, keyed or not, while the scaling turns those 41 counts into a
// confident 5 W. Forward is dead, and the operator was told "too little
// forward power, turn the tune power up". So he turns it up, against a
// fault that has nothing to do with power, and the ADC still says 41.
//
// The counts decide now, and only fall back to watts when the caller
// supplied no counts at all.
QString SwrSweepController::deadRunReason() const
{
    const bool sawCounts = (m_result.maxFwdRaw > 0 || m_result.baselineRaw > 0);

    // (a) Counts were supplied and never left the idle reading. The most
    //     specific fault we can name, and the one where advice about
    //     power is actively misleading.
    if (sawCounts && m_result.maxFwdRaw <= m_result.baselineRaw + kMinRawRise) {
        return QStringLiteral(
                   "Der Vorlauf-ADC bewegt sich nicht: ruhend %1, beim "
                   "Senden höchstens %2 — über %3 Punkte kein Anstieg. "
                   "Die Ruhezahl stammt von deinem Gerät, kurz vor dem "
                   "Sweep, mit ausgeschaltetem Sender. Bleibt der Wert "
                   "beim Tasten darauf stehen, entsteht keine HF oder "
                   "der Koppler meldet sie nicht. An der Leistung liegt "
                   "es nicht — drücke TUNE von Hand und sieh zu, ob die "
                   "Zahl steigt.")
            .arg(m_result.baselineRaw)
            .arg(m_result.maxFwdRaw)
            .arg(kAbortDeadRun);
    }

    // (b) No counts, and the watts are not a small reading but no
    //     reading. Same advice: check by hand, do not wind the power up.
    if (!sawCounts && m_result.maxFwdW < kSilentBridgeW) {
        return QStringLiteral(
                   "Der Richtkoppler hat über %1 Punkte nichts gemeldet "
                   "— höchstens %2 W, das ist kein kleiner Messwert "
                   "sondern keiner. Drücke TUNE von Hand und sieh nach, "
                   "ob Vorlauf angezeigt wird. An der Leistung liegt es "
                   "nicht.")
            .arg(kAbortDeadRun)
            .arg(m_result.maxFwdW, 0, 'f', 2);
    }

    // (c) A real but too-small reading. Here, and only here, more power
    //     is the remedy.
    return QStringLiteral(
               "Zu wenig Vorlauf über %1 Punkte — höchstens %2 W "
               "gemessen, ab %3 W ist die Anzeige eine Messung. "
               "Tune-Leistung höher stellen.")
        .arg(kAbortDeadRun)
        .arg(m_result.maxFwdW, 0, 'f', 2)
        .arg(m_minFwdW, 0, 'f', 1);
}

void SwrSweepController::closePoint()
{
    SwrSweepPoint pt;
    pt.freqHz = m_plan.freqAt(m_index);
    if (m_accN > 0) {
        pt.fwdW = m_accFwd / m_accN;
        const double revW = m_accRev / m_accN;

        // ── Did the bridge respond? ──────────────────────────────────
        //
        // Against the radio's own idle reading, not against a fixed
        // number of watts. On a 10 W radio at one watt the coupler
        // gives a small reading — small is fine, absent is not, and
        // only the baseline can tell those apart.
        //
        // The watts floor stays as the fallback for callers that hand
        // over no raw count (the tests), and as a second opinion when a
        // baseline could not be taken.
        const bool haveRaw = (m_accFwdRawPeak > 0 || m_baselineRaw > 0);
        const bool responded =
            haveRaw
                ? (m_accFwdRawPeak > m_baselineRaw + kMinRawRise)
                : (pt.fwdW >= m_minFwdW);

        // ── The ratio, from counts rather than watts ──────────────────
        //
        // See setBridgeRatio() for why. In short: the scaled watts have
        // a per-board offset already subtracted and clamped at zero,
        // this radio has no pedestal for that offset to remove, and so
        // every small REAL reverse reading was being deleted and turned
        // into SWR exactly 1.00.
        //
        // Against the idle baseline instead, which this sweep measured
        // for itself moments before keying.
        if (responded) {
            double gamma = 0.0;
            const int fwdDelta = int(m_accFwdRawPeak) - int(m_baselineRaw);
            const int revDelta = int(m_accRevRawPeak) - int(m_baselineRevRaw);
            if (haveRaw && fwdDelta > 0) {
                gamma = (double(std::max(0, revDelta)) / double(fwdDelta))
                        * m_bridgeRatio;
            } else if (pt.fwdW > 0.0) {
                // No counts to work from — the tests, and anything that
                // hands over watts alone.
                gamma = std::sqrt(std::clamp(revW, 0.0, pt.fwdW) / pt.fwdW);
            }
            gamma = std::clamp(gamma, 0.0, 0.999);
            pt.swr = (gamma >= 0.999) ? 99.0
                                      : std::min(99.0,
                                                 (1.0 + gamma) / (1.0 - gamma));
        }
    }
    m_result.points.append(pt);
    m_result.maxFwdW   = std::max(m_result.maxFwdW, pt.fwdW);
    m_result.maxFwdRaw = std::max(m_result.maxFwdRaw, m_accFwdRawPeak);
    m_result.maxRevRaw = std::max(m_result.maxRevRaw, m_accRevRawPeak);
    emit pointReady(m_index, pt.freqHz, pt.swr, pt.fwdW);
    emit progressChanged(m_index + 1, m_plan.points);

    // Open-feedline guard: a run of essentially-total reflection is
    // "no antenna", not "bad antenna" — stop burning the PA on it.
    if (pt.swr >= kAbortSwr) {
        if (++m_highSwrRun >= kAbortSwrRun) {
            finish(false, QStringLiteral(
                "SWR >= %1 on %2 consecutive points — open feedline?")
                    .arg(kAbortSwr).arg(kAbortSwrRun));
            return;
        }
    } else {
        m_highSwrRun = 0;
    }

    // ── Nothing is being measured ────────────────────────────────────
    //
    // The mirror of the guard above. A run of points with no usable
    // forward reading means the bridge is not telling us anything, and
    // carrying on means transmitting another forty-odd times to learn
    // the same nothing. 2026-08-14 that is exactly what happened: the
    // full plan was keyed at 1 W tune power and the verdict — "no valid
    // measurements, forward power too low?" — arrived at the end, with
    // a question mark.
    //
    // The reason names the watts, because "too low" is not actionable
    // and "0.2 W measured, 0.5 W needed" is.
    if (pt.swr <= 0.0) {
        if (++m_deadRun >= kAbortDeadRun) {
            finish(false, deadRunReason());
            return;
        }
    } else {
        m_deadRun = 0;
    }

    ++m_index;
    stepToNextPoint();
}

void SwrSweepController::finish(bool completed, const QString& reason)
{
    m_watchdog.stop();
    m_stepTimer.stop();
    m_result.completed  = completed;
    m_result.abortReason = reason;

    // ── The flat 1.00 ────────────────────────────────────────────────
    //
    // If the reverse ADC never climbed clear of its own idle reading,
    // every SWR in this result is 1.00 by arithmetic and none of them
    // is a measurement. Only flagged when something was measured at
    // all — a sweep with no forward reading has its own, louder
    // problem, and two complaints about one silence help nobody.
    m_result.reverseNeverMoved =
        (m_result.validPoints() > 0)
        && m_sawAnyRaw
        && (m_result.maxRevRaw <= m_result.baselineRevRaw + kMinRevRise);
    if (!reason.isEmpty()) {
        emit reasonChanged(reason);
    }
    // Release the carrier FIRST on every path, then settle before the
    // TX-frequency restore (mirrors the TwoToneController release
    // choreography and its 300 ms Thetis-derived settle).
    if (m_mox) {
        keyTune(false);
    }
    m_state = State::Finishing;
    m_stepTimer.start(m_tuneSettleMs);
}

} // namespace Longpath
