// =================================================================
// third_party/mshv_msk144/msk144_fft.h  (Longpath)
// =================================================================
//
// Die eine FFT, die MSHVs MSK144-Dekoder braucht -- als eigene
// kleine Klasse statt MSHVs `F2a`.
//
// ── Warum nicht MSHVs F2a uebernehmen ───────────────────────────────
//
// `HvDecoderMs/decoderpom.{h,cpp}` [2.76.7] haelt sechs Plan-Caches
// (`HvThr0`..`HvThr5`, einer je Faden) und dazu, auf Dateiebene,
// zwoelf statische Felder der Groesse `NPAMAX+NPAMA_`:
//
//     static double complex ca_c2c0[NPAMAX+NPAMA_];   // ×6
//     static double         da_d2c0[NPAMAX+NPAMA_];   // ×6
//
// `NPAMAX` ist 1 441 000. Das sind je komplexes Feld 23 MB, je
// reelles 11,5 MB -- rund **207 MB statischer Speicher**, fest im
// Programm, ob MSK144 laeuft oder nicht. MSHV kann sich das leisten,
// weil dort alle Dekoder daran haengen. Longpath laedt MSK144 als
// ein Applet unter vielen.
//
// Dazu kommt, dass `F2a` an `setup_c2c_d2c_()` haengt, das mit einem
// globalen Sperrflag und `usleep()` arbeitet -- eine Warteschleife
// fuer MSHVs eigenes Fadenmodell, die in Longpath nichts bewacht.
//
// ── Was uebernommen ist: die Vereinbarung ───────────────────────────
//
// Gelesen, nicht uebersetzt -- `HvThr::four2a_c2c()` und
// `setup_c2c_d2c_()` aus `decoderpom.cpp` [2.76.7]. Daraus steht
// fest, und nur das zaehlt fuer den Dekoder:
//
// | | |
// | --- | --- |
// | `isign == -1` | `FFTW_FORWARD`  |
// | `isign == +1` | `FFTW_BACKWARD` |
// | `iform == 1`  | komplex nach komplex (das Einzige, was MSK144 ruft) |
// | Skalierung    | **keine** -- rohes FFTW, kein 1/N |
// | Wirkung       | an der Stelle, auf dem Feld des Aufrufers |
//
// Die fehlende Skalierung ist der Punkt, an dem man sich vertun
// kann: Hin- und Rueckweg hintereinander ergeben **N·x**, nicht x.
// Der Dekoder rechnet damit (`analytic_msk144_2` traegt sein
// `fac = 2/nfft` selbst), und wer hier still durch N teilt, macht
// jeden Pegel um den Faktor N falsch -- was wie ein zu leises Signal
// aussieht, nicht wie ein Fehler. `tests/tst_msk144_fft.cpp` haelt
// genau das fest.
//
// Der Planer-Schalter (`FFTW_ESTIMATE_PATIENT`, wie MSHV) ist
// absichtlich derselbe. Er aendert das Ergebnis nicht -- nur, wie
// lange FFTW nach einem Weg sucht.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

// no-port-check: Longpath-original. Eine eigene FFTW-Huelle; von
// MSHV ist die Vereinbarung uebernommen (oben als Tabelle), kein
// Quelltext.

#pragma once

#include <fftw3.h>

#include <vector>

#include "mshv_complex.h"

/// Eine komplexe FFT mit Plan-Gedaechtnis -- der Ersatz fuer MSHVs
/// `F2a` im MSK144-Dekoder.
///
/// Nicht fadensicher: jeder Faden haelt seine eigene. Genau so
/// benutzt MSHV seine sechs `HvThr`-Caches, nur dass die Auswahl
/// dort ein Zahlenargument war.
class Msk144Fft
{
public:
    Msk144Fft() = default;
    ~Msk144Fft();

    Msk144Fft(const Msk144Fft&) = delete;
    Msk144Fft& operator=(const Msk144Fft&) = delete;

    /// Komplexe FFT an der Stelle, **ohne** Skalierung.
    ///
    /// `isign == -1` ist der Hinweg, `isign == +1` der Rueckweg;
    /// `iform` ist bei MSK144 immer 1. Andere Werte tun nichts --
    /// genau wie MSHVs `setup_c2c_d2c_()`, das fuer eine unbekannte
    /// Mischung keinen Plan baut.
    void four2a_c2c(mshv_cdouble* a, int nfft, int isign, int iform);

    /// Wie viele Plaene im Gedaechtnis liegen. Nur fuer den
    /// Pruefstand: er belegt damit, dass der zweite Aufruf mit
    /// derselben Laenge keinen neuen Plan baut.
    int planCount() const { return int(m_plans.size()); }

private:
    struct Eintrag
    {
        int nfft = 0;
        int isign = 0;
        fftw_plan plan = nullptr;
        fftw_complex* puffer = nullptr;
    };

    /// Index in `m_plans`, oder -1. Absichtlich ein Index und
    /// kein Zeiger: `m_plans` waechst, und ein Zeiger in einen
    /// `std::vector` wird beim Wachsen ungueltig.
    int planFuer(int nfft, int isign);

    std::vector<Eintrag> m_plans;
};
