// =================================================================
// third_party/mshv_msk144/msk144_fft.cpp  (Longpath)
// =================================================================
//
// Herkunft, Vereinbarung und der Grund, warum MSHVs `F2a` nicht
// uebernommen ist: siehe msk144_fft.h.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

// no-port-check: Longpath-original, siehe Kopf von msk144_fft.h.

#include "msk144_fft.h"

#include <cstring>

Msk144Fft::~Msk144Fft()
{
    for (Eintrag& e : m_plans) {
        if (e.plan != nullptr) {
            fftw_destroy_plan(e.plan);
        }
        if (e.puffer != nullptr) {
            fftw_free(e.puffer);
        }
    }
}

int Msk144Fft::planFuer(int nfft, int isign)
{
    for (int i = 0; i < int(m_plans.size()); ++i) {
        if (m_plans[i].nfft == nfft && m_plans[i].isign == isign) {
            return i;
        }
    }

    // Geplant wird auf dem EIGENEN Puffer, nicht auf dem Feld des
    // Aufrufers. Das ist kein Geschmack: FFTW bindet einen Plan an
    // die Ausrichtung der Zeiger, mit denen er gebaut wurde. Wer auf
    // fremdem Speicher plant und spaeter auf anderem rechnet, bekommt
    // je nach Ausrichtung falsche Zahlen oder einen Absturz. MSHV
    // macht es genauso (`HvThr::four2a_c2c` plant auf `a1`).
    Eintrag e;
    e.nfft = nfft;
    e.isign = isign;
    e.puffer = static_cast<fftw_complex*>(
        fftw_malloc(sizeof(fftw_complex) * size_t(nfft)));
    if (e.puffer == nullptr) {
        return -1;
    }
    std::memset(e.puffer, 0, sizeof(fftw_complex) * size_t(nfft));

    const int richtung = (isign == -1) ? FFTW_FORWARD : FFTW_BACKWARD;
    e.plan = fftw_plan_dft_1d(nfft, e.puffer, e.puffer, richtung,
                              FFTW_ESTIMATE_PATIENT);
    if (e.plan == nullptr) {
        fftw_free(e.puffer);
        return -1;
    }

    m_plans.push_back(e);
    return int(m_plans.size()) - 1;
}

void Msk144Fft::four2a_c2c(mshv_cdouble* a, int nfft, int isign, int iform)
{
    // MSK144 ruft ausschliesslich iform == 1 (komplex nach komplex)
    // mit isign == -1 oder +1. Fuer alles andere baut MSHVs
    // `setup_c2c_d2c_()` keinen Plan und rechnet mit einem
    // uninitialisierten -- hier wird stattdessen nichts getan.
    if (a == nullptr || nfft <= 0 || iform != 1) {
        return;
    }
    if (isign != -1 && isign != 1) {
        return;
    }

    const int ip = planFuer(nfft, isign);
    if (ip < 0) {
        return;
    }
    Eintrag& e = m_plans[size_t(ip)];

    // std::complex<double> hat laut C++11 §26.4/4 dasselbe
    // Speicherbild wie double[2], und fftw_complex IST double[2].
    // Trotzdem wird Feld fuer Feld kopiert statt memcpy'd: das kostet
    // bei den hier benutzten Laengen nichts Messbares und bleibt
    // richtig, falls eine Werkzeugkette die Garantie einmal nicht
    // einhaelt.
    for (int i = 0; i < nfft; ++i) {
        e.puffer[i][0] = a[i].real();
        e.puffer[i][1] = a[i].imag();
    }

    fftw_execute(e.plan);

    // Keine Skalierung. Siehe die Tabelle im Kopf von msk144_fft.h --
    // Hin- und Rueckweg ergeben N·x, und der Dekoder rechnet damit.
    for (int i = 0; i < nfft; ++i) {
        a[i] = mshv_cdouble(e.puffer[i][0], e.puffer[i][1]);
    }
}
