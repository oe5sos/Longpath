// =================================================================
// src/core/BakenEmpfangZweit.cpp  (Longpath)
// =================================================================
// no-port-check: Longpath-eigen. Beschreibung: BakenEmpfangZweit.h.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "core/BakenEmpfangZweit.h"

#include <algorithm>
#include <cmath>

namespace Longpath {

BakenEmpfangZweit::BakenEmpfangZweit(BakenZweitZugang zugang)
    : m_zugang(std::move(zugang))
{
}

BakenEmpfangZweit::~BakenEmpfangZweit()
{
    // Der Ring verschwindet mit uns: vorher den Abgriff loesen.
    beende();
}

bool BakenEmpfangZweit::beginne(QString* warum)
{
    if (!m_zugang.kann()) {
        if (warum) { *warum = QStringLiteral("This radio has no second receiver"); }
        return false;
    }
    if (m_zugang.wunschHz() > 0.0) {
        if (warum) { *warum = QStringLiteral("Second receiver is in use (FT8)"); }
        return false;
    }
    m_ring.reset();
    m_zugang.abgriff(&m_ring);
    m_belegt = true;
    m_wunsch = 0.0;
    m_abgelehnt = false;
    return true;
}

void BakenEmpfangZweit::stimme(double traegerHz)
{
    if (!m_belegt || !gehoertUnsNoch()) { return; }
    const double hz = traegerHz - kTonHz;
    m_wunsch = hz;
    if (!m_zugang.setze(hz)) { m_abgelehnt = true; }
}

bool BakenEmpfangZweit::gehoertUnsNoch() const
{
    // Vor dem ersten Abstimmen ist er frei; danach steht dort unser Wunsch.
    return std::abs(m_zugang.wunschHz() - m_wunsch) < 1.0;
}

int BakenEmpfangZweit::liesTon(float* mono, int hoechstens)
{
    if (!m_belegt || hoechstens <= 0) { return 0; }
    const int werte = std::min(m_ring.available(), hoechstens * 2) & ~1;
    if (werte <= 0) { return 0; }
    m_stereo.resize(static_cast<size_t>(werte));
    const int gelesen = m_ring.read(m_stereo.data(), werte);
    // DAX liefert auf beiden Kanaelen dasselbe.
    for (int i = 0; i < gelesen / 2; ++i) {
        mono[i] = m_stereo[static_cast<size_t>(2 * i)];
    }
    return gelesen / 2;
}

bool BakenEmpfangZweit::sendet() const
{
    return m_zugang.sendet();
}

QString BakenEmpfangZweit::abbruchGrund() const
{
    if (!m_belegt) { return {}; }
    if (!m_zugang.kann()) { return QStringLiteral("Radio disconnected"); }
    if (m_abgelehnt || (m_wunsch > 0.0 && m_zugang.wunschHz() <= 0.0)) {
        return QStringLiteral("The radio refused the second receiver");
    }
    if (!gehoertUnsNoch()) { return QStringLiteral("Second receiver was taken over"); }
    return {};
}

void BakenEmpfangZweit::beende()
{
    if (!m_belegt) { return; }
    m_belegt = false;
    // Hat ihn inzwischen jemand anderes (FT8), gehoeren ihm auch Frequenz
    // und Tonabgriff: dann nichts anfassen.
    if (m_wunsch > 0.0 && m_zugang.wunschHz() > 0.0 && !gehoertUnsNoch()) { return; }
    if (m_wunsch > 0.0 && m_zugang.kann()) { m_zugang.setze(0.0); }
    m_zugang.abgriff(nullptr);
    m_wunsch = 0.0;
}

} // namespace Longpath
