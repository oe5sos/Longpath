// =================================================================
// third_party/mshv_msk144/msk144_crc13.h  (Longpath)
// =================================================================
//
// CRC-13 fuer MSK144 — ohne boost.
//
// ── Warum es diese Datei gibt ───────────────────────────────────────
//
// MSK144s heutiges Format traegt 77 Nutzbits und **13 Bit CRC**. Das
// Tor, hinter dem eine dekodierte Zeile erst gemeldet wird, ist
// dieser CRC: stimmt er nicht, verwirft der Dekoder die Zeile.
//
// Sowohl WSJT-X (`lib/crc13.cpp` [2.7.0]) als auch MSHV
// (`genmesage_msk.cpp:434` [2.76.7]) rechnen ihn mit **boost**:
//
//     return boost::augmented_crc<13, 0x15D7>(data, length);
//
// Longpath hat kein boost und bekommt auch keines — nicht fuer eine
// Schieberegisterrechnung von zwanzig Zeilen.
//
// ── Warum man das nicht „einfach nachschreiben" darf ────────────────
//
// Ein falsch gerechneter CRC fuehrt nicht zu falschen Zeilen. Er
// fuehrt dazu, dass **gar nichts** durchkommt: jede richtig
// dekodierte Nachricht fliegt am Tor heraus. Und das sieht genau so
// aus wie „keine Station da" — also wie Funkwetter, nicht wie ein
// Fehler. Bei Meteorscatter, wo ohnehin minutenlang nichts kommt,
// wuerde das wochenlang nicht auffallen.
//
// ── Also gemessen, nicht hergeleitet ───────────────────────────────
//
// MSHVs Quellbaum bringt eine Kopie von boost mit
// (`src/HvMsPlayer/libsound/boost/crc.hpp`). Gegen **die** wurde
// diese Fassung gefahren, am 2026-11-04:
//
//     ungleich: 0 von 200000
//
// 200 000 Zufallsbloecke zu 12 Byte, jeder mit den letzten 13 Bit
// auf null gesetzt (so ruft `chkcrc13a` es). Kein einziger
// Unterschied. Zwoelf dieser Werte stehen als Festwerte in
// `tests/tst_msk144_crc13.cpp` — gemessen, nicht gerechnet.
//
// ── Was „augmented" heisst ──────────────────────────────────────────
//
// boosts `augmented_crc` haengt die 13 Nullbits **nicht selbst** an;
// der Aufrufer liefert sie mit. Darum nullt `chkcrc13a` Byte 10 und
// 11 und maskiert Byte 9 mit 0xF8, bevor es ueber zwoelf Byte
// rechnet. Kein Anfangswert, kein Xor am Ende, hoechstes Bit zuerst.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

// no-port-check: Longpath-original. Von MSHV/WSJT-X ist die
// Vereinbarung uebernommen (Polynom 0x15D7, 13 Bit, augmented),
// kein Quelltext — beide rufen dort nur boost.

#pragma once

#include <cstdint>

/// Das abgeschnittene Polynom. WSJT-X `lib/crc13.cpp:11` [2.7.0]:
/// `#define POLY 0x15D7`. MSHV `genmesage_msk.cpp:425` [2.76.7]
/// schreibt dasselbe.
static constexpr uint16_t kMsk144Poly13 = 0x15D7;

/// CRC-13 ueber `length` Byte, hoechstes Bit zuerst, ohne
/// Anfangswert und ohne Xor am Ende — wie
/// `boost::augmented_crc<13, 0x15D7>`.
///
/// Der Aufrufer liefert die 13 Nullbits mit (siehe Kopf).
uint16_t msk144_crc13(const unsigned char* data, int length);
