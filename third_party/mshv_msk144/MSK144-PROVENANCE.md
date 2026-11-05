# MSK144 aus MSHV — Herkunft, Umfang, offener Umbau

 Dieses Blatt hält fest, was übernommen wurde und was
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


---

# Der Umbau — Stand 2026-11-04 abends

## Was jetzt hier liegt

| Datei | Herkunft | Art |
| --- | --- | --- |
| `msk144_decode.cpp` | `HvDecoderMs/decodermsk144.cpp` [2.76.7] | 2824 Zeilen, **180 geaendert**, alle nach den sechs Regeln unten |
| `msk40_decode.cpp` | `HvDecoderMs/decodermsk40.cpp` [2.76.7] | 1851 Zeilen, **7 ohne Gegenstueck** (unten einzeln aufgefuehrt) |
| `msk144_decoder.{h,cpp}` | aus `decoderms.h` herausgeloest | die Klasse `Msk144Decoder` |
| `msk144_fft.{h,cpp}` | Longpath-original, Vereinbarung von `F2a` | die eine FFT |
| `msk144_pom.{h,cpp}` | `decoderpom.cpp` + `decoderms.cpp` + `decoderjtms.cpp` | **elf** Helfer (waren acht) |
| `mshv_complex.h` | Longpath-original | die Komplex-Schicht |

Beide Dekoderdateien **uebersetzen fehlerfrei** (`clang++ -std=c++20
-fsyntax-only`).

## Die sechs mechanischen Regeln

Jede geaenderte Zeile in beiden Dateien faellt unter genau eine:

| | von | nach |
| --- | --- | --- |
| 1 | `DecoderMs::` | `Msk144Decoder::` |
| 2 | `double complex` | `mshv_cdouble` |
| 3 | `pomAll.` | *(weg -- freie Funktionen)* |
| 4 | `creal`/`cimag`/`cabs`/`conj` | `mshv_*` |
| 5 | `I` | `mshv_I` |
| 6 | die zwei `#include` | Longpath-Pfade |

Nachgeprueft mit einem Skript, das jede Originalzeile normalisiert und
mit der neuen vergleicht: **msk144_decode.cpp -- 0 Zeilen ausserhalb
der Regeln.**

## Die sieben Zeilen in msk40_decode.cpp, die NICHT darunter fallen

| Zeile | Was | Warum |
| --- | --- | --- |
| 15 | der `config_rpt_msk40.h`-Pfad | Regel 6 |
| 871, 872, 880, 881, 882 | `DecFt8_0->` / `DecFt4_0->` / `DecQ65->SetStHisCall*` | MSHV schob dieselben Stationsdaten in SEINE FT8-/FT4-/Q65-Dekoder weiter. Die gibt es hier nicht: Longpaths FT8/FT4 laufen ueber ft8_lib. **Die fuenf Zeilen stehen als Kommentar an ihrer Stelle**, damit sichtbar bleibt, was fehlt. Sie aendern am MSK-Dekodieren nichts -- sie teilten nur fremden Dekodern etwas mit. |
| 1559 | `msg.midRef(0,n)` → `msg.mid(0,n)` | Qt6 hat `QString::midRef` entfernt. `mid` kopiert statt zu zeigen; fuer `.contains()` dasselbe Ergebnis. |

## Was der Uebersetzer nachgereicht hat — und grep nicht fand

Die Messung vom Vormittag sagte „acht PomAll-Helfer". Es sind **elf**.
Die drei fehlenden waren mit grep unsichtbar, weil sie im Dekoder
**ohne `pomAll.`-Praefix** gerufen werden -- upstream sind sie
Methoden der Sammelklasse selbst:

* `zero_int_beg_end` (`decoderms.cpp`)
* `dot_product_da_da` (`decoderjtms.cpp` -- in der **JTMS**-Datei)
* `polyfit` + ihr `determ` (`decoderpom.cpp`, 146 Zeilen)

Das ist die Lehre: **eine Suche nach dem Praefix findet nur, was ein
Praefix hat.** Der Uebersetzer findet alles.

Ebenso nachgereicht: `tweak1` (`decoderms.cpp:1054-1074`) -- die eine
Methode, die der MSK144-Dekoder ruft und die upstream nicht in seiner
eigenen Datei steht. Sie liegt jetzt in `msk144_decoder.cpp`.

## Die Methoden, nachgezaehlt

| | |
| --- | --- |
| lebende Methoden in `decodermsk144.cpp` | **35** (nicht 38 -- fuenf stehen upstream in Kommentarbloecken: `SetMyGridMsk144ContM`, `SetPerodTime`, `analytic_msk144`, `maxloc_da_end_to_beg`, eine zweite `analytic_msk144_2`) |
| lebende Methoden in `decodermsk40.cpp` | **19** |
| Zustandsgroessen mit `s_` | **21** (`s_period_time` zaehlt nicht -- die Methode, die sie setzt, ist auskommentiert) |

Dabei aufgefallen und geprueft, weil es eine Falle waere:
`maxval_da_beg_to_end` gibt es in MSHV **zweimal** -- als
`PomAll::`-Methode und als `DecoderMs::`-Methode in
`decodermsk40.cpp:18`. Die zweite steht in einem Kommentarblock, ist
also tot, und beide Rumpfe sind Zeichen fuer Zeichen gleich (`i++`
gegen `++i`). Kein Unterschied, aber beim naechsten Mal wieder
nachsehen.

## Drei Dinge, die anders sind als in MSHV

**1. 25,2 MB liegen auf dem Haufen.** `s_corrs`, `s_corrd` und
`h_msk144_2` sind upstream je `double complex [524500]`, feste
Mitglieder der Sammelklasse. Als Mitglieder der neuen Klasse waere
jedes Objekt 25 MB gross -- eines auf dem Stapel wuerde jeden Faden
ueberlaufen lassen. Jetzt Zeiger, vom Konstruktor belegt. Der
Rechencode bleibt dabei Wort fuer Wort gleich: er greift nur mit
`[i]` zu, nie mit `sizeof` oder `&` (nachgeprueft).

**2. Die vier Ausgaben sind virtuelle Methoden.** `emit` ist in Qt ein
leeres Makro, `emit X(…)` also schon `this->X(…)`. Damit braucht die
Klasse kein `Q_OBJECT` -- kein moc in `third_party/`. Longpath haengt
eine `Msk144Senke` daran.

**3. Die FFT ist Longpaths eigene.** MSHVs `F2a` haelt sechs
Plan-Caches mit zwoelf statischen Feldern der Groesse `NPAMAX+NPAMA_`
(= 1 441 000) -- rund **207 MB statischer Speicher**, fest im
Programm, ob MSK144 laeuft oder nicht. Uebernommen ist nur die
**Vereinbarung**: `isign` -1/+1, `iform` 1, **keine Skalierung**.
Siehe `msk144_fft.h`.

## Die eine Stelle, an der C99 und std::complex auseinandergehen

Beim Uebersetzen aufgefallen, nicht beim Lesen:

```c
double deltah = -creal( (a-b) / (2*c-a-b) );
//                                ^ int * complex<double>
```

C99 befoerdert die `2`. `std::complex<T>` hat seine Operatoren nur
fuer **genau** `T` -- `int * complex<double>` findet keinen
Kandidaten. Nachgeliefert in `mshv_complex.h` (acht Operatoren fuer
`int` gemischt mit `mshv_cdouble`), statt im Dekoder jedes `2*` zu
`2.0*` zu machen: `int` nach `double` ist bis 2^53 verlustfrei, und
im fremden Rechencode an verteilten Stellen zu greifen ist der
riskantere Weg. Dass die Operatoren fehlen, bricht den Uebersetzer
**laut** ab -- darum ist Nachliefern hier kein Risiko.

## Was gemessen und belegt ist

| | |
| --- | --- |
| `tst_msk144_fft` | **14 Faelle gruen.** Gegenprobe gefahren: ein eingebautes `1/N` auf dem Rueckweg laesst **4 Faelle fallen** (64 Zusicherungen) -- und `dieFftIstLinear` bleibt dabei gruen, weshalb Linearitaet allein nichts belegt. |
| `tst_msk144_pom` | 14 Faelle gruen (die ersten acht Helfer) |
| `tst_mshv_complex` | 10 Faelle gruen, Erwartungswerte aus einem echten C99-Programm gemessen |
| `tst_msk144_decoder_laeuft` | **11 Faelle gruen**, 15,4 s. Darunter `derWegFuehrtBisZurLdpcNaht`: der Dekoder laeuft bei Rauschen wirklich durch Suche, Takt, Mittelung und Entzerrer bis an die LDPC-Naht -- ein Lauf, der nur schweigt, weil er vorne aussteigt, belegt nichts. |

Beim Binden fiel noch ein Doppelter auf: `update_recent_calls` hatte
einen Rumpf in `msk144_decoder.cpp` **und** den echten aus
`msk40_decode.cpp:775`. Die Deklaration im Kopf war schon weg, die
Definition nicht -- das sieht der Uebersetzer nicht, nur der Binder.

## Was noch fehlt

**1. Die LDPC-/Nachrichtenschicht** (`Msk144Nachrichten`, elf
Methoden, derzeit eine Attrappe im Pruefstand). Von MSHV gebraucht:
`bpdecode144`, `bpdecode128_90`, `bpdecode40`, `encode_msk40`,
`hash_msk40`, `hash`, `save_hash_call_my_his_r1_r2`, `genmsk`,
`unpackmsg144`, `unpack77`, `Get_C1_C2_RX_Calls`.

**Der Entwurf dafuer steht schon fest, und zwar aus einem gemessenen
Grund.** `ss_msk144ms == false` -- der heutige Weg -- nimmt
`bpdecode128_90` + `unpack77`, und das sind **dieselben 77 Bit wie
FT8**: der Dekoder liest `i3` aus Bit 74-76 und `n3` aus 71-73, genau
wie `third_party/ft8_lib/ft8/message.c`. MSHVs eigene 77-Bit-Schicht
(`HvPackUnpackMsg/pack_unpack_msg{,77}`, **4043 Zeilen**) waere also
eine zweite Kopie von etwas, das Longpath hat.

Und das ist nicht nur Verdopplung, sondern eine Falle mit Namen: am
Vormittag desselben Tages wurde `message.c` um **Typ 5
(EU-VHF-Contest)** erweitert, weil dort jede Contest-Station still
durchfiel. Eine zweite 77-Bit-Schicht haette diese Behebung nicht --
FT8 lese den Contest, MSK144 nicht, und niemand saehe, warum. Fuer
einen 2-m-Contest ist das genau der Fall, der zaehlt.

Also: von MSHV kommen die **MSK-eigenen** Stuecke (die drei
LDPC-Dekoder, der 128/90-Code, `encode_msk40`, das alte 72-Bit-Format),
die **77 Bit** kommen aus ft8_lib. `unpack77` ist die Naht.

**2. Die Anbindung.** Ein siebter `AudioEngine`-Abgriff, ein Applet,
die Sendeseite. MSK144 laeuft in 15-s-Folgen mit kurzen Bursts --
`Ft8Stream`s Takt taugt dafuer nicht. Der laufende Weg
(`msk_144_40_rtd`) ist der wichtige: ein Burst dauert Bruchteile einer
Sekunde, auf das Fensterende zu warten heisst, ihn zu verpassen.

**3. Vier Naehte sind noch leere Rumpfe:** `SetBackColor`
(Zeilenfarbe) und `update_recent_calls` kommen zwar aus MSHV, aber
`SetBackColor` sendet in Longpath noch nichts. Aendern am Dekodieren
nichts.


---

# Die 77 Bit: Naht statt zweiter Schicht (2026-11-04 abends)

## Die Entscheidung, und warum sie nicht um Zeilen geht

MSHVs `GenMsk` haengt an
`HvMsPlayer/libsound/HvPackUnpackMsg/pack_unpack_msg{,77}.{h,cpp}` --
**4043 Zeilen**, davon 2427 die 77-Bit-Schicht.

Die hat Longpath schon: `third_party/ft8_lib/ft8/message.c`.

Dass MSK144 dieselben 77 Bit traegt, ist nicht Vermutung, sondern
steht im Dekoder selbst (`msk144_decode.cpp`, `bpdecode128_90`-Zweig):

```
n3=4*decoded77[71] + 2*decoded77[72] + decoded77[73];
i3=4*decoded77[74] + 2*decoded77[75] + decoded77[76];
```

Dieselben Bitlagen, die `message.c` liest.

**Der Grund gegen eine zweite Schicht ist nicht Sparsamkeit.** Am
Vormittag desselben Tages wurde `message.c` um **Typ 5
(EU-VHF-Contest)** erweitert, weil dort jede Contest-Station still
durchfiel: upstream lief der Typ in den `default`-Zweig und die
Zeile wurde verworfen. Eine zweite 77-Bit-Schicht haette diese
Behebung nicht. FT8 lese den Contest, MSK144 nicht -- und niemand
saehe, warum. Fuer einen 2-m-Contest, wo Meteorscatter der Weg ueber
1000 km ist, ist das genau der Fall, der zaehlt.

`tests/tst_msk144_ende_zu_ende.cpp` haelt das fest: eine
Typ-5-Zeile geht durch die ganze Kette und kommt mit Austausch und
Locator zurueck.

## Was dabei noch herausfiel: eine Tabelle fuer beide

Weil beide Betriebsarten durch dieselbe Schicht gehen, benutzen sie
auch **dieselbe Rufzeichen-Hashtabelle** (`Ft8Rufzeichenspeicher`).
MSK144 sendet Rufzeichen teils nur als 12- oder 22-Bit-Streuwert; ein
Rufzeichen, das vorher auf FT8 im Klartext kam, loest MSK144 dann
auf. Mit zwei getrennten Schichten waere das nicht so.

Belegt mit Gegenprobe: ohne Merken bleiben die Klammern stehen, mit
Merken kommen beide Rufzeichen im Klartext.

## Ein Export in ft8_lib, statt einer zweiten Rechnung

`save_callsign()` ist in `message.c` **static**. MSK144 braucht es
aber vorher: MSHVs `save_hash_call_my_his_r1_r2()` legt das eigene
und das Gegen-Rufzeichen ab, BEVOR eine Nachricht da ist.

Darum: **ein** neuer Export, `ftx_message_save_callsign()`, der nur
`save_callsign()` ruft. Nicht die Formel nachschreiben -- der
Streuwert haengt an einer einzigen Zeile
(`47055833459 * n58 >> 42`, `message.c:960`), und zwei Stellen
koennen auseinanderlaufen. Auseinandergelaufene Streuwerte heissen:
Rufzeichen bleibt `<...>`, und niemand sieht, warum.

## Der LDPC-Kern

| Code | wofuer | Rundlauf |
| --- | --- | --- |
| (128,90) | heute, 77 Nutzbits + 13 CRC | 200 von 200 |
| (128,80) | das alte „MSKMS" | 100 von 100 |
| (32,16) | MSK40, Kurznachrichten | 100 von 100 |

Fehlerkorrektur gemessen (`bpdecode128_90`, LLR 6,0, 20 Runden):

| gekippte Bits | wiederhergestellt |
| --- | --- |
| 1 | 100 von 100 |
| 2 | 100 von 100 |
| 3 | **84 von 100** |

Die 84 sind kein Fehler im Umbau. WSJT-X ruft fuer MSK144 in
`lib/msk144decodeframe.f90:98` ebenfalls **nur** `bpdecode128_90` --
ohne das `osd128_90`, das sein eigenes Pruefprogramm
(`ldpcsim128_90.f90:112`) danach noch anhaengt. Belief-Propagation
allein ist bei 128 Bit und 38 Pruefbits bei drei Fehlern nicht
sicher. Die Uebernahme ist an dieser Stelle also treu.

Und der Fall, der im Contest zaehlt: **reines Rauschen, 0 von 300
gingen auf.**

## Der CRC-13 ohne boost

WSJT-X (`lib/crc13.cpp`) und MSHV (`genmesage_msk.cpp:434`) rufen
beide `boost::augmented_crc<13, 0x15D7>`. Longpath hat kein boost.

Ein falscher CRC-13 erzeugt keine falschen Zeilen -- er laesst
**keine** durch, und das sieht wie Funkwetter aus. Darum gemessen,
nicht hergeleitet: gegen MSHVs eigene boost-Kopie,
**0 von 200000 ungleich**. Gegenprobe: LSB-zuerst faellt in 2
Faellen, Anfangswert 0x1FFF in 3.

## Die Puffer, die der Aufrufer schulden muss (gemessen)

Bevor irgendetwas verdrahtet wird: die beiden Eingaenge haben
Anforderungen, die man nicht errat. Gelesen aus der Quelle und mit
Markierungen im Puffer **nachgemessen**
(`tests/tst_msk144_decoder_laeuft.cpp`, drei Faelle):

| Eingang | Puffer muss gross sein | gueltige Proben | aendert die Proben? |
| --- | --- | --- | --- |
| `msk_144_40_rtd` | **8192** (`NFFT1`) | **7168** (`NZ`) | **ja** |
| `msk_144_40_decode` | `npts` | `npts`, hoechstens 360000 (30 s) | **ja** |

**Die 8192 sind die Falle.** `msk_144_40_rtd` nimmt einen Block von
7168 Proben, nullt aber 7168..8191 selbst
(`msk144_decode.cpp:2428`). Wer nur 7168 hergibt, schreibt 1024
doubles in fremden Speicher -- und das faellt ohne
AddressSanitizer irgendwann an einer ganz anderen Stelle auf.
Nachgemessen: nach einem Aufruf stehen **0 von 1024** Markierungen
noch.

**Beide teilen die Proben an der Stelle durch `rms/2`**
(`:2425` und `:2784`). Der Ring des Tonabgriffs darf also nicht
direkt hineingegeben werden -- es muss eine Kopie sein.

Der Volldekoder braucht dagegen **nicht** bis zur Zweierpotenz:
das Nullen bis `nfft` passiert im **komplexen** Puffer
(`analytic_msk144_2`: `c[j]=0` fuer j in npts..nfft), nicht in `dat`.
Nachgemessen: Markierungen direkt hinter den Proben bleiben stehen.

Der Blockabstand gibt damit auch den Takt vor: 7168 Proben bei
12000 Hz sind **0,597 s**. Das ist die Spanne, in der ein
Meteor-Burst sichtbar wird -- auf das Fensterende zu warten heisst,
ihn zu verpassen.

## Der Takt steht (2026-11-05)

`src/core/Msk144Stream.{h,cpp}` -- nicht fensterweise wie
`Ft8Stream`, sondern alle **0,597 s** (7168 Proben bei 12 kHz).

Warum nicht fensterweise: eine FT8-Aussendung dauert 12,6 s und ist
erst am Fensterende vollstaendig. Ein Meteor-Burst dauert
Bruchteile einer Sekunde -- auf das Fensterende zu warten heisst
nicht „spaeter melden", sondern den Burst verpassen: er ist dann
einer von 180 000 Proben.

**Entweder laufend oder am Stueck, nicht beides.** MSHV entscheidet
mit `s_f_rtd` (`decoderms.cpp:2057-2058`). Uebernommen, und zwar
bewusst: beides zusammen kostet doppelt Rechenzeit und erzeugt jede
Zeile zweimal. Longpaths Vorgabe ist laufend.

`EndRtdPeriod()` wird NICHT gerufen -- MSHV tut das nur beim alten
Format (`decoderms.cpp:2143`: `if (ss_msk144ms && s_f_rtd)`).

### Die elf Felder, die MSHV meldet

Aus `print_rtd_decode_text` gelesen; dass Feld **6** die Nachricht
ist, bestaetigt `SetDecodetTextMsk2DL` von der anderen Seite (es
liest genau `list.at(6)` und sucht darin das eigene Rufzeichen).

| Nr. | Inhalt |
| --- | --- |
| 0 | Zeitstempel (`s_time`) |
| 1 | Zeit in der Periode |
| 3 | Stoerabstand in dB |
| 6 | **die Nachricht** |
| 10 | Kennung + Leerzeichen + Tonlage |

Eine Zeile mit dem eigenen Rufzeichen meldet MSHV **zweimal**
(`SetDecodetTextMsk2DL` sendet beide Signale). Der Takt verwirft
die zweite -- sonst stuende jeder Anruf doppelt da.

### `s_time` ist nicht Zierde

`msk144_decode.cpp:2397` stellt den Doppelten-Filter zurueck, wenn
`s_time_last != s_time` oder `tsec` kleiner wird. Bliebe `s_time`
leer, traege allein `tsec` -- und das ginge gut, weil `s_istart` an
jeder Periodengrenze auf null geht. Es waere richtig aus dem
falschen Grund. Darum wird sie je Periode gesetzt.

### Der Umtaster verliert einmal, nicht laufend

Gemessen: erste Periode **22301** von 24000 Proben, zweite
**24000 von 24000**. r8brains Polyphasenfilter muss seine
Verzoegerungskette fuellen. Ueber ein 15-s-Fenster sind das die
ersten 0,14 s nach dem Einschalten -- harmlos, aber es darf spaeter
nicht fuer einen Fehler gehalten werden. `tst_msk144_takt` haelt
beides fest.

## Das Tor, das stumm zubleibt — der gefaehrlichste Punkt (05.11.)

`msk144_decode.cpp:2419`, im **laufenden** Dekoder:

```c
rms = sqrt(dot_product_da_da(dat,dat,NZ,0)/(double)NZ);
if (rms < 1.0) goto end;
```

Der laufende Weg gibt bei einem RMS unter **1,0** auf — ohne
Meldung, ohne Spur im Log. Longpaths Ton laeuft von −1 bis +1, der
RMS eines vollausgesteuerten Signals liegt also bei etwa 0,5.
**Damit dekodiert nie etwas, und es sieht aus wie „keine Station".**

Bei Meteorscatter, wo ohnehin minutenlang nichts kommt, waere das
wochenlang nicht aufgefallen.

**Gemessen am 2026-11-05** mit einer selbst erzeugten Aussendung,
27 Kombinationen aus Versatz (0/128/432), Rahmenzahl (8/7/3) und
Suchtiefe (1/2/3):

| | |
| --- | --- |
| Proben in Longpaths Maßstab (±1) | **0 von 27** |
| Proben in MSHVs Maßstab (±3277) | **27 von 27** |

Der Volldekoder las sie in **beiden** Faellen — er hat kein solches
Tor (`:2781` normiert und prueft nur auf null). Genau darum war der
Befund so leicht zu uebersehen: ein Weg ging, der andere nicht.

Der Maßstab ist nicht erfunden, sondern MSHVs eigener.
`decoderms.cpp:2697` fuellt seinen Puffer mit

```c
static_dat0[i] = (double)raw_in_s[i] * 0.000390625;   // = 1/2560, von 24 Bit
```

MSHVs Ton laeuft also bis 8388607/2560 ≈ **3277**. Das ist der
Faktor in `Msk144Stream::kProbenMassstab`.

`tests/tst_msk144_sender.cpp` haelt das als eigenen Fall fest
(`ohneDenMassstabOeffnetDasTorNicht`): dieselbe Aussendung, einmal
in jedem Maßstab, und nur die zweite kommt durch. Nimmt jemand den
Faktor spaeter heraus, faellt der Lauf.

## Sender gegen eigenen Empfaenger (05.11.)

Die Zahlen des Senders, aus `genmsk` gelesen und nachgemessen:

| | |
| --- | --- |
| Symbole je Rahmen | 144 |
| Proben je Symbol | `nsps = 6 * koef_srate` |
| Rahmen bei 12 kHz | **864** Proben = **72 ms** (= `NSPM`) |
| Tonlagen | 1000 und 2000 Hz (`f0 = 1000`, `df = 1000`) |
| Vollaussteuerung | 8380000 von 8388607 |

Die zwei Tonlagen folgen aus der Rechnung: 12000/6 = 2000 Baud, MSK
weicht um ein Viertel davon ab, also 1500 ± 500 Hz. Im Pruefstand
ueber die Nulldurchgaenge gemessen, nicht aus dem Quelltext
abgelesen.

**Ein einzelner Rahmen von 72 ms reicht** — der kuerzeste Burst, der
eine ganze Nachricht traegt. Das ist die Grenze, um die es bei
Meteorscatter geht, und sie ist belegt.

Dabei gefunden: `genmsk` ging ohne Pack-Schicht in
`m_pack->pack77()` auf einem Nullzeiger (SIGSEGV). Upstream konnte
das nicht passieren — dort war die Pack-Schicht ein festes Mitglied
der Gott-Klasse. Jetzt gibt es null Proben zurueck: „keine
Aussendung" ist besser als ein Rahmen aus Nullen, den man dann auch
noch sendet.

## Die Kette ist durchgaengig (05.11.)

Abgriff → Takt → Dekoder → LDPC → 77 Bit → Fenster:

| Stueck | wo |
| --- | --- |
| siebter Abgriff | `AudioEngine::setMsk144Tap` |
| Takt | `src/core/Msk144Stream.{h,cpp}` |
| Dekoder | `third_party/mshv_msk144/msk144_decode.cpp` |
| LDPC | `third_party/mshv_msk144/msk144_encode.cpp` |
| 77 Bit | `src/core/Msk144Pack77.{h,cpp}` → ft8_lib |
| Fenster | `src/gui/applets/Msk144Applet.{h,cpp}` |

**Das Applet ist in `MainWindow` erzeugt und angemeldet**, mit Tor
auf DIGU/DIGL wie FT8 und **ab Werk AUS** (MSK144 rechnet alle
0,6 s; wer kein Meteorscatter macht, soll das nicht mitlaufen
haben). `tests/tst_msk144_applet.cpp` prueft genau das -- weil
„gebaut, aber nicht erreichbar" in diesem Baum schon einmal
zugeschlagen hat (`WavRecorder`, `IqRecorder`,
`RecordingScheduler`, `PlaybackRadioConnection`: fertig, mit
Pruefstaenden, nirgends erzeugt).

**Das Fenster raeumt nicht je Periode.** Das ist der Unterschied
zum FT8-Applet, und keine Geschmacksfrage: ein Burst um 20:14:03,4
ist nicht weniger wert, weil um 20:14:15 die Periode zu Ende war.
Die Zeit in der Tabelle ist Periodenbeginn plus Lage im Fenster --
bei Meteorscatter ist genau diese Lage die halbe Information.

**Die Gestaltung steht noch aus.** `CLAUDE.local.md`: „Technik
Nereus, Design ich." Das Applet folgt dem Muster, das beim CW- und
RTTY-Dekoder abgenommen ist (Statuszeile, Tabelle, eine Reihe
Knoepfe), die Spalten sind die von WSJT-X. Eine eigene
Gestaltungsrunde hat es nicht gehabt.

## Die Sendequelle (05.11.)

`src/core/Msk144Tx.{h,cpp}` — `Msk144TxSource : TxMicRouter`, wie
`Ft8TxSource`, mit **einem** Unterschied, der die Betriebsart
ausmacht: der Rahmen **wiederholt sich**.

`Ft8TxSource` spielt eine Kurve von 12,6 s einmal ab. Wer das fuer
MSK144 uebernimmt, sendet 72 ms und dann 14,9 s Stille — und die
Gegenstation hoert nichts, weil die Meteorspur irgendwann in diesen
14,9 s kommt. `tests/tst_msk144_sendequelle.cpp` greift darum
**mitten in den Strom** und verlangt dort einen ganzen Rahmen.
Gegenprobe gefahren: `break` statt `pos = 0` (FT8s Verhalten) laesst
zwei Faelle fallen.

### Kein Umtaster auf der Sendeseite

Der erste Entwurf baute den Rahmen bei 12 kHz und tastete auf
48 kHz um. **Das ging nicht:** r8brains Polyphasenfilter muss seine
Verzoegerungskette fuellen, und bei EINEM Rahmen von 864 Proben
kommt nichts heraus — `vorbereiten` gab jedes Mal falsch zurueck.
Derselbe Effekt wie im Empfang (dort die ersten 0,14 s), nur dass
hier das ganze Stueck kuerzer ist als die Anlaufzeit.

MSHV hat dafuer einen Parameter, und zwar genau dafuer:

```c
dt   = 1.0 / (samfac * GEN_SAMPLE_RATE);
nsps = 6 * koef_srate;
```

Mit `GEN_SAMPLE_RATE = 48000` und `koef_srate = 4` werden aus 6
Proben je Symbol 24 — dieselbe Symboldauer, viermal so fein
abgetastet. 144 × 24 = **3456** Proben, genau ein Rahmen bei
48 kHz. Der Umtaster entfaellt damit ganz: ein Rechenschritt
weniger und eine Fehlerquelle weniger.

### Der Beleg, dass der 48-kHz-Weg richtig rechnet

Gegen den Dekoder belegt ist der **12-kHz**-Rahmen. Der
48-kHz-Rahmen muss also derselbe sein — und zwar exakt, weil
`dpha = twopi*f*dt` bei vierfacher Rate ein Viertel so gross ist
und viermal so oft kommt.

Nur: `genmsk` dreht die Phase **vor** dem Schreiben
(`pha = pha + dpha;` dann `t_iwave[k] = …`). Die erste geschriebene
Probe hat also schon einen Schritt hinter sich, und gleich sind die
Reihen bei **j = 4k+3**, nicht bei j = 4k.

Der erste Vergleich (bei 4k) ergab eine Abweichung von
**5 925 554** von 8 380 000 — also gar keine Aehnlichkeit. Mit dem
richtigen Index: **hoechstens 2**, und das ist die Rundung auf
`int`. Eine Zeile Vorzeichen-Arithmetik zwischen „gar nichts passt"
und „auf eins genau".

### Was die Quelle NICHT tut

Sie tastet den Sender nicht. Wie bei `Ft8TxSource` mit Absicht: wer
tastet, entscheidet auch ueber SWR-Grenze und Bandkante, und das
gehoert zu `BandPlanGuard` (`CLAUDE.local.md`: „Keine Ansicht, kein
Regler und kein Vorwahlsatz umgeht ihn").

## Was weiterhin fehlt

### 1. Die Sendequelle hat KEINEN Aufrufer

`Msk144TxSource` ist gebaut, hat 13 Pruefffaelle und wird
**nirgends im Programm erzeugt** — nachgezaehlt am 2026-11-05:

```
grep -rn 'Msk144TxSource' src/ | grep -v 'core/Msk144Tx'
   0 Treffer
```

Das steht hier so deutlich, weil genau diese Falle in diesem Baum
schon zugeschlagen hat: `WavRecorder`, `IqRecorder`,
`RecordingScheduler` und `PlaybackRadioConnection` sind fertig, mit
Pruefstaenden, und werden nirgends erzeugt — jahrelang als
„Complete" gefuehrt (`CLAUDE.md`, Zeile 3M). **MSK144 kann hoeren,
nicht sprechen.**

Was dazwischen liegt, ist nicht Tipparbeit: wer sendet, muss tasten,
und wer tastet, faellt unter die harte Grenze
(`CLAUDE.local.md`: „sollte SWR ueber 2,5 sein, bitte nicht
senden"; `BandPlanGuard` ist die Autoritaet, „keine Ansicht, kein
Regler und kein Vorwahlsatz umgeht ihn"). Dazu gehoert die
Ablaufsteuerung — wann in der Periode angefangen wird, wie lange,
und wer abbricht. Das ist eine Entscheidung des Betreibers, keine
meine.

### 2. ~~Die Wellenform fuer den Entzerrer~~ — erledigt, mit Befund

**Nachgemessen am 2026-11-05: der Weg ist erreichbar.**
`msk144signalquality` ruft `genmsk` (mit `f_generate = false`, nur
fuer die Tonfolge), und seit der Dekoder eine echte
Nachrichtenschicht hat, laeuft das.

**Dabei ein echter Fehler in Longpaths Verdrahtung gefunden:
`s_mode` stand auf 7.** Die Begruendung war „>6 heisst 12000 Hz"
(`decoderms.cpp:623-624`) — die Abtastrate stimmt damit auch, aber
die Nummer bedeutet noch etwas anderes:

```c
if (s_mode == 0 || s_mode == 12)   // msk144 msk144ms  (decoderms.cpp:2054)
```

**0 IST MSK144.** Und `s_mode` wird an `genmsk` weitergegeben, das
`i4tone` nur in `if (mode == 0 || mode == 12)` fuellt. Mit 7 bleibt
die Tonfolge **ganz auf null** — der Entzerrer haette seine
Bezugskurve aus einem einzigen Dauerton gebaut und den Empfang
**verschlechtert**, sobald jemand ihn einschaltet. Nichts haette es
gemeldet.

Jetzt 0, und `tst_msk144_sender.cpp` nagelt es fest: mit Modus 0
kommen Toene, mit Modus 7 **null**.

### Die Trainingstore, falls sich jemand wundert

```c
if ((snr > 5.0 && nbiterrors < 7)
    && (fabs(t0 - tlast_sq) > 0.072) && msg_has_dxcall)
    is_training_frame = true;
```

Also: ein **starkes** Signal (ueber 5 dB), wenige Bitfehler,
mindestens ein Rahmen Abstand zum letzten Trainingsrahmen, und das
Gegenrufzeichen in der Nachricht — wobei `msg_has_dxcall` an
`indx_dxcall >= 4` haengt, der Stelle des Rufzeichens im Text. In
„CQ OE5SOS JN78" ist die 3, in „OE3ABC OE5SOS +03" die 7: **auf
einen CQ-Ruf wird nicht trainiert**, nur auf die Station, die man
arbeitet.

Angewendet wird der Entzerrer ausserdem nur, wenn er eingeschaltet
ist (`SetMsk144RxEqual`, 0/1/2/3). Ab Werk ist er aus. Longpath hat
dafuer noch keinen Schalter in der Flaeche — das gehoert in die
Gestaltungsrunde.

### 3. Das alte 72-Bit-Format (MSHVs „MSKMS")

ft8_lib kennt es
nicht; `unpackmsg144`/`unpackmsg`/`packmsg` melden „nicht
aufgegangen". Der Dekoder nimmt diesen Weg nur bei gesetztem
`ss_msk144ms`, im Normalbetrieb also nie. Wer es will, muesste
MSHVs `pack_msg.cpp`/`unpack_msg.cpp` (1487 Zeilen) nachholen.

### 4. Zwei leere Rumpfe

 `SetBackColor` (Zeilenfarbe) und die Weiterleitung an Longpaths
Logbuch. Aendern am Dekodieren nichts.

### 5. Die Gestaltung des Applets

`CLAUDE.local.md`: „Technik Nereus, Design ich."

### Und der Betrieb am Gerät

Nichts davon war auf einer Antenne. Meteorscatter laesst sich am
Schreibtisch nicht belegen — es braucht einen Meteorschauer oder
eine verabredete Verbindung.
