// =================================================================
// third_party/mshv_msk144/mshv_complex.h  (Longpath)
// =================================================================
//
// C99-Komplexe fuer C++ — ohne `_Complex`.
//
// ── Warum es diese Datei gibt ───────────────────────────────────────
//
// MSHV rechnet mit C99-Komplexen. `decoderms.h:8-9` macht dafuer:
//
//     #include <complex.h>
//     #define complex _Complex
//
// GCC und Clang uebersetzen das auch in C++ — als Erweiterung.
// **MSVC nicht.** Und das faellt nicht auf: `ci.yml` baut Windows mit
// MinGW (GCC), `release.yml` mit MSVC. Die CI kann einen MSVC-Bruch
// grundsaetzlich nicht fangen; gemerkt haben wir das am 2026-10-22,
// als das erste Windows-Paket seit zwei Wochen abbrach (vier
// Arrays variabler Laenge in ft8_lib, siehe dessen PROVENANCE).
//
// ── Warum eine Schicht statt hundert Aenderungen ────────────────────
//
// Der Dekoder hat 68 Zeilen mit `complex` und 53 Aufrufe von
// `creal`/`cimag`/`cabs`, dazu 22 Stellen mit `I` als imaginaerer
// Einheit. Jede davon einzeln umzuschreiben hiesse, an hundert
// Stellen in fremdem Rechencode zu stehen — und jede davon kann man
// falsch machen, ohne dass es auffaellt: ein vertauschtes Vorzeichen
// im Imaginaerteil ergibt immer noch Zahlen.
//
// Diese Schicht macht aus `double complex` ein `std::complex<double>`
// und stellt dieselben Namen bereit. Im Dekoder aendert sich dann
// genau eine Sorte Zeile: die Typangabe. Der Rechencode bleibt Wort
// fuer Wort, wie LZ2HV ihn geschrieben hat.
//
// `std::complex<double>` hat dasselbe Speicherbild wie `_Complex
// double` (C++11 §26.4/4 garantiert das ausdruecklich), und alle
// Operatoren, die der Code benutzt (`+`, `-`, `*`, `/`, gemischt mit
// `double`), sind dafuer definiert.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

// no-port-check: Longpath-original. Eine Uebersetzungsschicht, kein
// portierter Code — sie bildet C99-Namen auf die C++-Bibliothek ab.

#pragma once

#include <complex>
#include <cmath>

/// Der Typ, der im Dekoder `double complex` ersetzt.
using mshv_cdouble = std::complex<double>;

/// Die imaginaere Einheit. Im C99-Code steht sie als `I`:
///     cb[i] = cbi[i] + cbq[i]*I;
/// Mit `double * mshv_cdouble` und `double + mshv_cdouble` ergibt das
/// denselben Ausdruck wie vorher.
static const mshv_cdouble mshv_I(0.0, 1.0);

inline double mshv_creal(const mshv_cdouble& z) { return z.real(); }
inline double mshv_cimag(const mshv_cdouble& z) { return z.imag(); }
inline double mshv_cabs (const mshv_cdouble& z) { return std::abs(z); }
inline mshv_cdouble mshv_conj(const mshv_cdouble& z) { return std::conj(z); }

// ── Ganze Zahlen gemischt mit Komplexen ────────────────────────────
//
// Hier liegt der EINE Unterschied, an dem C99 und `std::complex`
// wirklich auseinandergehen -- und er fiel erst beim Uebersetzen des
// Dekoders auf, nicht beim Lesen:
//
//     double deltah = -creal( (a-b) / (2*c-a-b) );
//                                      ^
//
// In C99 ist `2 * (double _Complex)` selbstverstaendlich: die 2 wird
// befoerdert. `std::complex<T>` hat seine Operatoren dagegen nur fuer
// **genau** `T` -- `int * complex<double>` findet keinen Kandidaten
// und der Uebersetzer bricht ab (`deduced conflicting types for
// parameter '_Tp'`).
//
// Zwei Wege gab es: im Dekoder jedes `2*` zu `2.0*` machen, oder die
// Operatoren hier nachliefern. Der zweite ist der richtige. Der
// erste hiesse, in fremdem Rechencode an Stellen zu greifen, die
// man beim Lesen nicht wiederfindet -- und davon gibt es im Dekoder
// mehrere, verteilt ueber Korrelation, Spitzeninterpolation und
// Entzerrung. Jede davon kann man falsch treffen.
//
// Dass das nichts verschiebt, haengt an einer harten Zusage: `int`
// nach `double` ist bis 2^53 **verlustfrei**. Die Zahlen, um die es
// geht, sind 2, 3, 6 und dergleichen.
//
// Der Uebersetzer bricht hier NICHT still ab, wenn diese Operatoren
// fehlen -- er bricht laut ab. Das ist der Grund, warum sie
// nachgeliefert statt umgangen werden duerfen: ein Fehler, der
// sicher auffaellt, ist kein Risiko.

inline mshv_cdouble operator*(int a, const mshv_cdouble& z)
{ return double(a) * z; }
inline mshv_cdouble operator*(const mshv_cdouble& z, int a)
{ return z * double(a); }
inline mshv_cdouble operator/(int a, const mshv_cdouble& z)
{ return double(a) / z; }
inline mshv_cdouble operator/(const mshv_cdouble& z, int a)
{ return z / double(a); }
inline mshv_cdouble operator+(int a, const mshv_cdouble& z)
{ return double(a) + z; }
inline mshv_cdouble operator+(const mshv_cdouble& z, int a)
{ return z + double(a); }
inline mshv_cdouble operator-(int a, const mshv_cdouble& z)
{ return double(a) - z; }
inline mshv_cdouble operator-(const mshv_cdouble& z, int a)
{ return z - double(a); }
