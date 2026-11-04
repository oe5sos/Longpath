# MSK144 aus MSHV — Herkunft, Umfang, offener Umbau

**Stand 2026-11-04: die Quellen liegen, der Umbau hat noch nicht
begonnen.** Dieses Blatt hält fest, was übernommen wurde und was
zwischen hier und einem laufenden Dekoder liegt — damit beim nächsten
Einstieg niemand die Messung wiederholen muss.

## Warum MSK144

Betreiber am 2026-11-04 zum FT8-Stand: „ziel ist es, alles zu haben."
Von den offenen Betriebsarten (Q65, WSPR, MSK144) ist **MSK144 für
den 2-m-Contest die wertvollste**: Meteorscatter ist auf 2 m der Weg,
auf dem Verbindungen über 1000 km zustande kommen.

## Upstream

- **Projekt:** MSHV (Multi Stream HV) 2.76.7, Hrisimir Hristov, LZ2HV
- **Lizenz:** GPLv3 — `LICENSE` hier ist die Kopie aus dem Quellbaum
  (627 Zeilen). Longpath ist ebenfalls GPLv3, kein Konflikt.
- Vollständige Herkunftsangaben: `docs/attribution/MSHV-PROVENANCE.md`

MSHV ist selbst eine C++-Neufassung der WSJT-X-Dekoder. Die Kopfzeile
jeder Datei nennt beide Seiten und bleibt unverändert stehen.

## Was hier liegt

| Datei | Herkunft im MSHV-Baum | Zeilen |
| --- | --- | --- |
| `msk144_decode.cpp` | `HvDecoderMs/decodermsk144.cpp` | 2824 |
| `msk144_encode.cpp` | `HvMsPlayer/libsound/HvGenMsk/genmesage_msk.cpp` | 1388 |
| `nhash.{h,cpp}` | `nhash.{h,cpp}` | 577 |
| `genmesage_msk.h`, `bpdecode_msk*.h`, `config_rpt_msk40.h` | `HvMsPlayer/libsound/HvGenMsk/` | 586 |

Zusammen 5375 Zeilen. **Byte für Byte wie upstream** — noch keine
Zeile geändert.

## Die Messung, die vor dem Umbau stand

Die Sorge war, dass MSK144 an MSHVs Gott-Klasse `DecoderMs` klebt
(`decoderms.h`, 1405 Zeilen, 831 Deklarationen, an der alle Dekoder
hängen). Sie war unbegründet:

* **38 von 39** gerufenen `DecoderMs::`-Methoden sind in
  `decodermsk144.cpp` selbst definiert.
* Aus der Hilfssammlung `PomAll` werden genau **acht** Funktionen
  gebraucht, alle Fortran-Idiome:
  `cshift1`, `indexx_msk`, `maxloc_da_beg_to_end`,
  `maxloc_da_end_to_beg`, `maxval_da_beg_to_end`,
  `sum_dca_mplay_conj_dca`, `zero_double_beg_end`,
  `zero_double_comp_beg_end`.
* **21 Zustandsvariablen** (alle `s_`-prefixiert): `s_HisCall`,
  `s_MyCall`, `s_MyBaseCall`, `s_corrd`, `s_corrs`, `s_decoder_deep`,
  `s_fopen`, `s_istart`, `s_list_rpt_msk`, `s_mousebutton`,
  `s_msglast`, `s_msglastswl`, `s_msk144_2s8`, `s_msk144rxequal_d`,
  `s_msk144rxequal_s`, `s_nsnrlast`, `s_nsnrlastswl`,
  `s_pcoeffs_msk144`, `s_time`, `s_time_last`, `s_trained_msk144`.

Damit ist MSK144 in eine eigene Klasse lösbar.

## Was der Umbau braucht — drei Stücke

### 1. `_Complex` muss weg (MSVC)

MSHV rechnet mit C99-Komplexen: `decoderms.h:8-9` macht
`#include <complex.h>` und `#define complex _Complex`. GCC und Clang
übersetzen das in C++, **MSVC nicht**.

Das ist genau die Falle, die schon einmal zugeschlagen hat: `ci.yml`
baut Windows mit **MinGW**, `release.yml` mit **MSVC** — die CI kann
einen MSVC-Bruch grundsätzlich nicht fangen. Siehe
`longpath-windows-msvc-vs-mingw` und die vier VLA-Stellen in
`third_party/ft8_lib/FT8LIB-PROVENANCE.md`.

Umfang: **68 Zeilen** mit `complex`, **53 Aufrufe** der
C99-Funktionen (`cabs` 12×, `cimag` 6×, `conjg` 18×, `creal` 17×).
Umzustellen auf `std::complex<double>` mit `.real()`, `.imag()`,
`std::conj()`, `std::abs()`.

### 2. Aus der Gott-Klasse in eine eigene

Eine Klasse `Msk144Decoder` mit den 38 Methoden, den 21
Zustandsvariablen und den acht Helfern. Die drei Methoden, die in
MSHV zur Oberfläche gehen (`SetDecodetTextMsk2DL`,
`print_rtd_decode_text`, `GetStandardRPT`), brauchen eine
Longpath-Schnittstelle statt der MSHV-GUI.

### 3. Anbindung

Ein siebter `AudioEngine`-Abgriff (wie FT8, RTTY, CW), ein Applet,
und die Sendeseite. MSK144 läuft in **15-s-Folgen mit kurzen Bursts**
— der Takt ist ein anderer als bei FT8, `Ft8Stream` taugt dafür
nicht.

## Der Beleg, der am Ende zählt

Sender gegen eigenen Empfänger: eine selbst erzeugte MSK144-Aussendung
muss der eigene Dekoder wieder lesen. Das fängt Tafel und
Bitreihenfolge in einem (siehe
`feedback-sender-gegen-eigenen-empfaenger`) — reicht aber **nicht**,
um die Bitlage gegen WSJT-X zu belegen: derselbe Fehler in beide
Richtungen hebt sich auf. Dafür braucht es, wie bei FT8 Typ 5, einen
unabhängigen Weg.

WSJT-X' Fortran-Original liegt vollständig unter `~/Longpath/wsjtx`
(`lib/msk144*.f90`, `lib/genmsk40.f90`) und ist die zweite Quelle.
