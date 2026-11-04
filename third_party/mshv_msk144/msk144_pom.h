// =================================================================
// third_party/mshv_msk144/msk144_pom.h  (Longpath)
// =================================================================
//
// Die zehn Hilfsfunktionen, die MSHVs MSK144-Dekoder aus seiner
// Sammelklasse `PomAll` braucht.
//
// Alles Fortran-Idiome, die es in C++ nicht gibt: `cshift` dreht ein
// Feld zyklisch, `maxloc` gibt den INDEX des Groessten (nicht den
// Wert), `indexx` sortiert indirekt. Sie stammen aus WSJT-X'
// Fortran-Original und sind in MSHV nachgebaut.
//
// Warum nur zehn: gemessen am 2026-11-04. `PomAll` hat weit ueber
// hundert Methoden und haengt an MSHVs Gott-Klasse; die ganze
// Sammlung zu uebernehmen hiesse, den halben MSHV-Baum mitzunehmen.
// Der MSK144-Dekoder ruft genau diese zehn. Siehe
// MSK144-PROVENANCE.md.
//
// Es waren zuerst acht. Die beiden letzten
// (`dot_product_da_da`, `zero_int_beg_end`) hat der Uebersetzer
// nachgereicht, nicht die Suche: sie werden im Dekoder OHNE
// `pomAll.`-Praefix gerufen, weil sie upstream Methoden der
// Sammelklasse selbst sind -- `dot_product_da_da` steht sogar in
// `decoderjtms.cpp`, der JTMS-Datei. Mit grep nach `pomAll.` waren
// sie unsichtbar.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

// no-port-check: Die Deklarationen gehoeren zu msk144_pom.cpp, das
// seine Herkunft im eigenen Kopf traegt.

#pragma once

#include "mshv_complex.h"

/// Ein Feld zyklisch verschieben (Fortran `cshift`). Positives `ish`
/// schiebt nach links.
void cshift1(mshv_cdouble* a, int cou_a, int ish);

/// Indirekt sortieren (Numerical Recipes `indexx`): `indx` kommt so
/// heraus, dass `arr[indx[0]] <= arr[indx[1]] <= …`. `arr` selbst
/// bleibt unberuehrt.
void indexx_msk(double* arr, int n, int* indx);

/// Der INDEX des groessten Werts im Bereich (Fortran `maxloc`) --
/// nicht der Wert. Von vorne bzw. von hinten gesucht; bei
/// Gleichstand entscheidet die Richtung.
int maxloc_da_beg_to_end(double* a, int a_beg, int a_end);
int maxloc_da_end_to_beg(double* a, int a_beg, int a_end);

/// Der groesste WERT im Bereich (Fortran `maxval`).
double maxval_da_beg_to_end(double* a, int a_beg, int a_end);

/// Summe von `a[i] * conj(b[k])` ueber den Bereich -- der Kern jeder
/// Korrelation im Dekoder.
mshv_cdouble sum_dca_mplay_conj_dca(mshv_cdouble* a, int a_beg,
                                    int a_end, mshv_cdouble* b);

/// Einen Bereich auf null setzen.
void zero_double_beg_end(double* d, int begin, int end);
void zero_double_comp_beg_end(mshv_cdouble* d, int begin, int end);
void zero_int_beg_end(int* d, int begin, int end);

/// Skalarprodukt zweier reeller Felder (Fortran `dot_product`),
/// wobei `b` um `offset_b` versetzt gelesen wird.
double dot_product_da_da(double* a, double* b, int size, int offset_b);

/// Kleinste Quadrate, Polynom vom Grad `nterms-1` (Bevington,
/// `POLFIT`). MSK40 braucht sie einmal, in `msk144signalquality`:
/// daraus kommen die drei Entzerrer-Koeffizienten.
///
/// `mode` waehlt die Gewichtung: +1 instrumentell (1/sigma²),
/// 0 ungewichtet, -1 statistisch (1/y). `chisqr` kommt mit heraus.
void polyfit(double* x, double* y, double* sigmay, int npts, int nterms,
             int mode, double* a, double& chisqr);
