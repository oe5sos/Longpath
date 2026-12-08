// =================================================================
// src/models/BakenEmpfangAktiv.cpp  (Longpath)
// =================================================================
// no-port-check: Longpath-eigen. Beschreibung: BakenEmpfangAktiv.h.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "models/BakenEmpfangAktiv.h"

#include "core/WdspTypes.h"
#include "models/SliceModel.h"

#include <algorithm>
#include <cmath>

namespace Longpath {

namespace {

bool gleicheFrequenz(double a, double b)
{
    return std::abs(a - b) < 0.5;
}

} // namespace

BakenEmpfangAktiv::BakenEmpfangAktiv(BakenAktivZugang zugang)
    : m_zugang(std::move(zugang))
{
}

BakenEmpfangAktiv::~BakenEmpfangAktiv()
{
    beende();
}

BakenEmpfangAktiv::Stand BakenEmpfangAktiv::lies(const SliceModel& s)
{
    Stand a;
    a.frequenz = s.frequency();
    a.betriebsart = static_cast<int>(s.dspMode());
    a.filterVon = s.filterLow();
    a.filterBis = s.filterHigh();
    a.rauschminderung = static_cast<int>(s.activeNr());
    a.anf = s.anfEnabled();
    a.apf = s.apfEnabled();
    a.rit = s.ritEnabled();
    a.ssql = s.ssqlEnabled();
    a.amsq = s.amsqEnabled();
    a.fmsq = s.fmsqEnabled();
    return a;
}

bool BakenEmpfangAktiv::beginne(QString* warum)
{
    auto nein = [warum](const QString& text) {
        if (warum) { *warum = text; }
        return false;
    };
    if (m_haelt) { return true; }
    const QString hindernis = m_zugang.kannNicht();
    if (!hindernis.isEmpty()) { return nein(hindernis); }
    SliceModel* s = m_zugang.scheibe();
    if (!s) { return nein(QStringLiteral("No active slice")); }
    if (s->locked()) { return nein(QStringLiteral("Unlock the VFO first")); }
    if (sendet()) { return nein(QStringLiteral("Not while transmitting")); }

    m_scheibe = s;
    m_grund.clear();
    m_vorher = lies(*s);
    m_haelt = true;
    // Zuerst die Leihe: schon das erste Umstellen darf nicht gespeichert
    // werden.
    m_zugang.leihe(s->sliceIndex(), [this] {
        m_grund = QStringLiteral("Beacon monitor stopped");
        gibZurueck();
    });
    m_ring.reset();
    m_zugang.abgriff(&m_ring, s->sliceIndex());

    s->setDspMode(DSPMode::USB);
    s->setFilter(kFilterVonHz, kFilterBisHz);
    s->setActiveNr(NrSlot::Off);
    s->setAnfEnabled(false);
    s->setApfEnabled(false);
    s->setRitEnabled(false);
    s->setSsqlEnabled(false);
    s->setAmsqEnabled(false);
    s->setFmsqEnabled(false);
    m_gestellt = lies(*s);
    return true;
}

void BakenEmpfangAktiv::stimme(double traegerHz)
{
    if (!m_haelt || !m_scheibe || sendet() || !abbruchGrund().isEmpty()) {
        return;
    }
    m_scheibe->setFrequency(traegerHz - kTonHz);
    m_gestellt.frequenz = m_scheibe->frequency();
}

int BakenEmpfangAktiv::liesTon(float* mono, int hoechstens)
{
    if (!m_haelt || hoechstens <= 0) { return 0; }
    const int werte = std::min(m_ring.available() / 2, hoechstens) * 2;
    if (werte <= 0) { return 0; }
    m_stereo.resize(static_cast<size_t>(werte));
    const int gelesen = m_ring.read(m_stereo.data(), werte) / 2;
    for (int i = 0; i < gelesen; ++i) {
        mono[i] = m_stereo[static_cast<size_t>(i) * 2];
    }
    return gelesen;
}

QString BakenEmpfangAktiv::name() const
{
    return m_scheibe ? QStringLiteral("Slice %1").arg(m_scheibe->sliceLetter())
                     : QStringLiteral("Slice (weg)");
}

bool BakenEmpfangAktiv::sendet() const
{
    return m_zugang.sendet();
}

QString BakenEmpfangAktiv::abbruchGrund() const
{
    if (!m_grund.isEmpty()) { return m_grund; }
    if (!m_haelt) { return QString(); }
    if (!m_scheibe) { return QStringLiteral("The slice was closed"); }
    if (!m_zugang.kannNicht().isEmpty()) { return QStringLiteral("Radio disconnected"); }
    if (m_scheibe->locked()) { return QStringLiteral("VFO was locked"); }
    if (!gleicheFrequenz(m_scheibe->frequency(), m_gestellt.frequenz)) {
        return QStringLiteral("Slice was retuned");
    }
    if (static_cast<int>(m_scheibe->dspMode()) != m_gestellt.betriebsart) {
        return QStringLiteral("Mode was changed");
    }
    return QString();
}

void BakenEmpfangAktiv::beende()
{
    gibZurueck();
}

void BakenEmpfangAktiv::gibZurueck()
{
    if (!m_haelt) { return; }
    m_haelt = false;
    m_zugang.abgriff(nullptr, -1);

    if (SliceModel* s = m_scheibe) {
        // Erst alles vergleichen, dann stellen: setDspMode() zieht den
        // Filter mit und verfaelschte sonst den Vergleich.
        const Stand jetzt = lies(*s);
        const bool gesperrt = s->locked();
        if (gesperrt) { s->setLocked(false); }
        if (gleicheFrequenz(jetzt.frequenz, m_gestellt.frequenz)) {
            s->setFrequency(m_vorher.frequenz);
        }
        // Betriebsart und Filter gehoeren zusammen: steht noch unsere
        // Betriebsart, kommen beide zurueck, sonst bleiben beide.
        if (jetzt.betriebsart == m_gestellt.betriebsart) {
            s->setDspMode(static_cast<DSPMode>(m_vorher.betriebsart));
            s->setFilter(m_vorher.filterVon, m_vorher.filterBis);
        }
        if (jetzt.rauschminderung == m_gestellt.rauschminderung) {
            s->setActiveNr(static_cast<NrSlot>(m_vorher.rauschminderung));
        }
        if (jetzt.anf == m_gestellt.anf) { s->setAnfEnabled(m_vorher.anf); }
        if (jetzt.apf == m_gestellt.apf) { s->setApfEnabled(m_vorher.apf); }
        if (jetzt.rit == m_gestellt.rit) { s->setRitEnabled(m_vorher.rit); }
        if (jetzt.ssql == m_gestellt.ssql) { s->setSsqlEnabled(m_vorher.ssql); }
        if (jetzt.amsq == m_gestellt.amsq) { s->setAmsqEnabled(m_vorher.amsq); }
        if (jetzt.fmsq == m_gestellt.fmsq) { s->setFmsqEnabled(m_vorher.fmsq); }
        if (gesperrt) { s->setLocked(true); }
    }
    // Zuletzt: jetzt darf wieder gespeichert werden.
    m_zugang.leihe(-1, {});
    m_scheibe = nullptr;
}

} // namespace Longpath
